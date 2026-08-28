#pragma once

#include "FixMessageConverter.hpp"
#include "Message.hpp"

#include <SessionID.h>

#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>

enum class FixRegistryErrorCode {
    UnknownSession,
    SessionNotLoggedOn,
    DuplicateClOrdId,
    UnknownOrigClOrdId,
    InactiveOrder,
    OwnershipMismatch,
    SymbolMismatch,
    SideMismatch,
    UnknownRequest,
    UnknownOrder,
    InvalidAssociation
};

class FixRegistryError : public std::runtime_error {
public:
    FixRegistryError(FixRegistryErrorCode code, const std::string& message)
        : std::runtime_error(message),
          code_(code) {
    }

    [[nodiscard]] FixRegistryErrorCode code() const {
        return code_;
    }

private:
    FixRegistryErrorCode code_;
};

struct FixSessionContext {
    FIX::SessionID fixSessionId;
    ClientSessionId clientSessionId;
    ClientId clientId;
    bool loggedOn;
};

enum class FixRequestKind {
    Submit,
    Cancel
};

struct FixRequestContext {
    RequestId requestId;
    FixRequestKind kind;
    FIX::SessionID fixSessionId;
    ClientSessionId clientSessionId;
    ClientId clientId;
    ClientOrderId clientOrderId;
    std::string clOrdId;
    std::string origClOrdId;
    bool enginePending;
};

struct FixOrderContext {
    FIX::SessionID fixSessionId;
    ClientSessionId clientSessionId;
    ClientId clientId;
    ClientOrderId clientOrderId;
    OrderId orderId;
    std::string clOrdId;
    std::string symbol;
    Side side;
    Price price;
    Quantity orderQuantity;
    OrderType orderType;
    TimeInForce timeInForce;
    bool active;
    Quantity cumulativeQuantity;
    std::uint64_t cumulativeNotional;
};

class FixSessionRegistry {
public:
    void registerSession(
        const FIX::SessionID& fixSessionId,
        ClientSessionId clientSessionId,
        ClientId clientId
    );
    void setLoggedOn(const FIX::SessionID& fixSessionId, bool loggedOn);
    [[nodiscard]] std::optional<FixSessionContext> sessionContext(
        const FIX::SessionID& fixSessionId
    ) const;

    InboundCommand prepareNewOrder(
        const FIX::SessionID& fixSessionId,
        const DecodedFixNewOrder& decoded
    );
    InboundCommand prepareCancel(
        const FIX::SessionID& fixSessionId,
        const DecodedFixCancel& decoded
    );

    [[nodiscard]] std::optional<FixRequestContext> requestContext(
        RequestId requestId
    ) const;
    [[nodiscard]] std::optional<FixOrderContext> orderContext(
        OrderId orderId
    ) const;
    [[nodiscard]] std::optional<FixOrderContext> orderContext(
        ClientId clientId,
        const std::string& clOrdId
    ) const;

    FixOrderContext associateOrder(RequestId requestId, OrderId orderId);
    FixOrderContext recordTrade(
        OrderId orderId,
        Quantity quantity,
        Price price
    );
    FixOrderContext setOrderActive(OrderId orderId, bool active);
    void finishRequest(RequestId requestId);
    void failRequest(RequestId requestId);

private:
    using ClientOrderKey = std::pair<ClientId, std::string>;

    FixSessionContext requireLoggedOnSession(
        const FIX::SessionID& fixSessionId
    ) const;
    RequestId allocateRequestId();
    ClientOrderId allocateClientOrderId();
    void reserveClOrdId(ClientId clientId, const std::string& clOrdId);

    mutable std::mutex mutex_;
    std::map<FIX::SessionID, FixSessionContext> sessions_;
    std::set<ClientOrderKey> usedClOrdIds_;
    std::map<ClientOrderKey, ClientOrderId> clientOrderIds_;
    std::map<ClientOrderId, FixOrderContext> ordersByClientOrderId_;
    std::map<OrderId, ClientOrderId> clientOrderIdByOrderId_;
    std::map<RequestId, FixRequestContext> requests_;
    ClientOrderId nextClientOrderId_{1};
    RequestId nextRequestId_{1};
};
