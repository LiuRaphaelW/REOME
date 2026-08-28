#include "FixSessionRegistry.hpp"

#include <limits>
#include <utility>

void FixSessionRegistry::registerSession(
    const FIX::SessionID& fixSessionId,
    ClientSessionId clientSessionId,
    ClientId clientId
) {
    std::lock_guard lock(mutex_);
    if (sessions_.contains(fixSessionId)) {
        throw std::invalid_argument("FIX session is already registered");
    }

    sessions_.emplace(
        fixSessionId,
        FixSessionContext{fixSessionId, clientSessionId, clientId, false}
    );
}

void FixSessionRegistry::setLoggedOn(
    const FIX::SessionID& fixSessionId,
    bool loggedOn
) {
    std::lock_guard lock(mutex_);
    auto location = sessions_.find(fixSessionId);
    if (location == sessions_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownSession,
            "FIX session is not configured"
        );
    }
    location->second.loggedOn = loggedOn;
}

std::optional<FixSessionContext> FixSessionRegistry::sessionContext(
    const FIX::SessionID& fixSessionId
) const {
    std::lock_guard lock(mutex_);
    auto location = sessions_.find(fixSessionId);
    if (location == sessions_.end()) {
        return std::nullopt;
    }
    return location->second;
}

InboundCommand FixSessionRegistry::prepareNewOrder(
    const FIX::SessionID& fixSessionId,
    const DecodedFixNewOrder& decoded
) {
    std::lock_guard lock(mutex_);
    const FixSessionContext session = requireLoggedOnSession(fixSessionId);
    reserveClOrdId(session.clientId, decoded.clOrdId);

    const ClientOrderId clientOrderId = allocateClientOrderId();
    const RequestId requestId = allocateRequestId();
    FixOrderContext order{
        fixSessionId,
        session.clientSessionId,
        session.clientId,
        clientOrderId,
        0,
        decoded.clOrdId,
        decoded.symbol,
        decoded.side,
        decoded.price,
        decoded.quantity,
        decoded.orderType,
        decoded.timeInForce,
        false,
        0,
        0
    };

    clientOrderIds_.emplace(
        ClientOrderKey{session.clientId, decoded.clOrdId},
        clientOrderId
    );
    ordersByClientOrderId_.emplace(clientOrderId, order);
    requests_.emplace(
        requestId,
        FixRequestContext{
            requestId,
            FixRequestKind::Submit,
            fixSessionId,
            session.clientSessionId,
            session.clientId,
            clientOrderId,
            decoded.clOrdId,
            "",
            true
        }
    );

    return InboundCommand{
        session.clientSessionId,
        Command{SubmitOrderCommand{
            requestId,
            Order{
                0,
                clientOrderId,
                session.clientId,
                decoded.price,
                decoded.orderType,
                decoded.quantity,
                decoded.quantity,
                decoded.side,
                decoded.timeInForce
            }
        }}
    };
}

InboundCommand FixSessionRegistry::prepareCancel(
    const FIX::SessionID& fixSessionId,
    const DecodedFixCancel& decoded
) {
    std::lock_guard lock(mutex_);
    const FixSessionContext session = requireLoggedOnSession(fixSessionId);
    reserveClOrdId(session.clientId, decoded.clOrdId);

    const ClientOrderKey originalKey{session.clientId, decoded.origClOrdId};
    auto clientOrderLocation = clientOrderIds_.find(originalKey);
    if (clientOrderLocation == clientOrderIds_.end()) {
        for (const auto& [key, ignored] : clientOrderIds_) {
            if (key.second == decoded.origClOrdId) {
                throw FixRegistryError(
                    FixRegistryErrorCode::OwnershipMismatch,
                    "Original order belongs to another client"
                );
            }
        }
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownOrigClOrdId,
            "Unknown OrigClOrdID"
        );
    }

    FixOrderContext& order = ordersByClientOrderId_.at(
        clientOrderLocation->second
    );
    if (order.fixSessionId != fixSessionId) {
        throw FixRegistryError(
            FixRegistryErrorCode::OwnershipMismatch,
            "Original order belongs to another FIX session"
        );
    }
    if (!order.active) {
        throw FixRegistryError(
            FixRegistryErrorCode::InactiveOrder,
            "Original order is no longer active"
        );
    }
    if (order.symbol != decoded.symbol) {
        throw FixRegistryError(
            FixRegistryErrorCode::SymbolMismatch,
            "Cancel symbol does not match original order"
        );
    }
    if (order.side != decoded.side) {
        throw FixRegistryError(
            FixRegistryErrorCode::SideMismatch,
            "Cancel side does not match original order"
        );
    }

    const RequestId requestId = allocateRequestId();
    requests_.emplace(
        requestId,
        FixRequestContext{
            requestId,
            FixRequestKind::Cancel,
            fixSessionId,
            session.clientSessionId,
            session.clientId,
            order.clientOrderId,
            decoded.clOrdId,
            decoded.origClOrdId,
            true
        }
    );

    return InboundCommand{
        session.clientSessionId,
        Command{CancelCommand{
            requestId,
            order.clientOrderId,
            session.clientId
        }}
    };
}

std::optional<FixRequestContext> FixSessionRegistry::requestContext(
    RequestId requestId
) const {
    std::lock_guard lock(mutex_);
    auto location = requests_.find(requestId);
    if (location == requests_.end()) {
        return std::nullopt;
    }
    return location->second;
}

std::optional<FixOrderContext> FixSessionRegistry::orderContext(
    OrderId orderId
) const {
    std::lock_guard lock(mutex_);
    auto orderLocation = clientOrderIdByOrderId_.find(orderId);
    if (orderLocation == clientOrderIdByOrderId_.end()) {
        return std::nullopt;
    }
    return ordersByClientOrderId_.at(orderLocation->second);
}

std::optional<FixOrderContext> FixSessionRegistry::orderContext(
    ClientId clientId,
    const std::string& clOrdId
) const {
    std::lock_guard lock(mutex_);
    auto orderLocation = clientOrderIds_.find(
        ClientOrderKey{clientId, clOrdId}
    );
    if (orderLocation == clientOrderIds_.end()) {
        return std::nullopt;
    }
    return ordersByClientOrderId_.at(orderLocation->second);
}

FixOrderContext FixSessionRegistry::associateOrder(
    RequestId requestId,
    OrderId orderId
) {
    std::lock_guard lock(mutex_);
    auto requestLocation = requests_.find(requestId);
    if (requestLocation == requests_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownRequest,
            "Unknown FIX request"
        );
    }
    if (requestLocation->second.kind != FixRequestKind::Submit || orderId == 0 ||
        clientOrderIdByOrderId_.contains(orderId)) {
        throw FixRegistryError(
            FixRegistryErrorCode::InvalidAssociation,
            "Invalid engine OrderID association"
        );
    }

    FixOrderContext& order = ordersByClientOrderId_.at(
        requestLocation->second.clientOrderId
    );
    if (order.orderId != 0) {
        throw FixRegistryError(
            FixRegistryErrorCode::InvalidAssociation,
            "FIX order already has an engine OrderID"
        );
    }
    order.orderId = orderId;
    clientOrderIdByOrderId_.emplace(orderId, order.clientOrderId);
    return order;
}

FixOrderContext FixSessionRegistry::recordTrade(
    OrderId orderId,
    Quantity quantity,
    Price price
) {
    std::lock_guard lock(mutex_);
    auto orderLocation = clientOrderIdByOrderId_.find(orderId);
    if (orderLocation == clientOrderIdByOrderId_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownOrder,
            "Unknown engine OrderID"
        );
    }

    FixOrderContext& order = ordersByClientOrderId_.at(orderLocation->second);
    if (price <= 0 || quantity == 0 ||
        quantity > order.orderQuantity - order.cumulativeQuantity ||
        static_cast<std::uint64_t>(price) >
            std::numeric_limits<std::uint64_t>::max() / quantity ||
        order.cumulativeNotional >
            std::numeric_limits<std::uint64_t>::max() -
                static_cast<std::uint64_t>(price) * quantity) {
        throw std::overflow_error("Invalid FIX trade accumulation");
    }

    order.cumulativeQuantity += quantity;
    order.cumulativeNotional += static_cast<std::uint64_t>(price) * quantity;
    if (order.cumulativeQuantity == order.orderQuantity) {
        order.active = false;
    }
    return order;
}

FixOrderContext FixSessionRegistry::setOrderActive(
    OrderId orderId,
    bool active
) {
    std::lock_guard lock(mutex_);
    auto orderLocation = clientOrderIdByOrderId_.find(orderId);
    if (orderLocation == clientOrderIdByOrderId_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownOrder,
            "Unknown engine OrderID"
        );
    }
    FixOrderContext& order = ordersByClientOrderId_.at(orderLocation->second);
    order.active = active;
    return order;
}

void FixSessionRegistry::finishRequest(RequestId requestId) {
    std::lock_guard lock(mutex_);
    auto location = requests_.find(requestId);
    if (location == requests_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownRequest,
            "Unknown FIX request"
        );
    }
    location->second.enginePending = false;
}

void FixSessionRegistry::failRequest(RequestId requestId) {
    std::lock_guard lock(mutex_);
    auto location = requests_.find(requestId);
    if (location == requests_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownRequest,
            "Unknown FIX request"
        );
    }
    location->second.enginePending = false;
    if (location->second.kind == FixRequestKind::Submit) {
        ordersByClientOrderId_.at(location->second.clientOrderId).active = false;
    }
}

FixSessionContext FixSessionRegistry::requireLoggedOnSession(
    const FIX::SessionID& fixSessionId
) const {
    auto location = sessions_.find(fixSessionId);
    if (location == sessions_.end()) {
        throw FixRegistryError(
            FixRegistryErrorCode::UnknownSession,
            "FIX session is not configured"
        );
    }
    if (!location->second.loggedOn) {
        throw FixRegistryError(
            FixRegistryErrorCode::SessionNotLoggedOn,
            "FIX session is not logged on"
        );
    }
    return location->second;
}

RequestId FixSessionRegistry::allocateRequestId() {
    if (nextRequestId_ == 0) {
        throw std::overflow_error("FIX RequestId space exhausted");
    }
    return nextRequestId_++;
}

ClientOrderId FixSessionRegistry::allocateClientOrderId() {
    if (nextClientOrderId_ == 0) {
        throw std::overflow_error("FIX ClientOrderId space exhausted");
    }
    return nextClientOrderId_++;
}

void FixSessionRegistry::reserveClOrdId(
    ClientId clientId,
    const std::string& clOrdId
) {
    if (clOrdId.empty()) {
        throw FixRegistryError(
            FixRegistryErrorCode::DuplicateClOrdId,
            "ClOrdID must not be empty"
        );
    }
    if (!usedClOrdIds_.emplace(clientId, clOrdId).second) {
        throw FixRegistryError(
            FixRegistryErrorCode::DuplicateClOrdId,
            "Duplicate ClOrdID"
        );
    }
}
