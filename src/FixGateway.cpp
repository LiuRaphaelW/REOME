#include "FixGateway.hpp"

#include <Fields.h>
#include <FixValues.h>
#include <fix44/BusinessMessageReject.h>

#include <stdexcept>
#include <utility>
#include <variant>

namespace {
Price averagePrice(const FixOrderContext& order) {
    if (order.cumulativeQuantity == 0) {
        return 0;
    }
    return static_cast<Price>(
        order.cumulativeNotional / order.cumulativeQuantity
    );
}

FixOrderStatus currentStatus(const FixOrderContext& order) {
    if (order.cumulativeQuantity == order.orderQuantity) {
        return FixOrderStatus::Filled;
    }
    if (order.active) {
        return order.cumulativeQuantity == 0
            ? FixOrderStatus::New
            : FixOrderStatus::PartiallyFilled;
    }
    return FixOrderStatus::Canceled;
}

FixCancelRejectReason cancelRejectReason(FixRegistryErrorCode code) {
    switch (code) {
        case FixRegistryErrorCode::DuplicateClOrdId:
            return FixCancelRejectReason::DuplicateClOrdId;
        case FixRegistryErrorCode::InactiveOrder:
            return FixCancelRejectReason::TooLateToCancel;
        case FixRegistryErrorCode::UnknownOrigClOrdId:
        case FixRegistryErrorCode::OwnershipMismatch:
            return FixCancelRejectReason::UnknownOrder;
        default:
            return FixCancelRejectReason::Other;
    }
}

std::string optionalField(const FIX::FieldMap& fields, int tag) {
    if (!fields.isSetField(tag)) {
        return "";
    }
    return fields.getField(tag);
}
}

FixGateway::FixGateway(
    MatchingEngineController::CommandQueue& commandQueue,
    MatchingEngineController::ReceiptQueue& receiptQueue,
    FixSessionRegistry& registry,
    FixMessageConverter converter,
    FixReceiptEncoder encoder,
    Sender sender
) : commandQueue_(commandQueue),
    receiptQueue_(receiptQueue),
    registry_(registry),
    converter_(std::move(converter)),
    encoder_(std::move(encoder)),
    sender_(std::move(sender)) {
    if (!sender_) {
        sender_ = [](FIX::Message& message, const FIX::SessionID& sessionId) {
            return FIX::Session::sendToTarget(message, sessionId);
        };
    }
}

void FixGateway::onCreate(const FIX::SessionID&) {
}

void FixGateway::onLogon(const FIX::SessionID& sessionId) {
    try {
        registry_.setLoggedOn(sessionId, true);
    } catch (const FixRegistryError&) {
    }
}

void FixGateway::onLogout(const FIX::SessionID& sessionId) {
    try {
        registry_.setLoggedOn(sessionId, false);
    } catch (const FixRegistryError&) {
    }
}

void FixGateway::toAdmin(FIX::Message&, const FIX::SessionID&) {
}

void FixGateway::toApp(FIX::Message&, const FIX::SessionID&)
    EXCEPT(FIX::DoNotSend) {
}

void FixGateway::fromAdmin(
    const FIX::Message&,
    const FIX::SessionID&
) EXCEPT(
    FIX::FieldNotFound,
    FIX::IncorrectDataFormat,
    FIX::IncorrectTagValue,
    FIX::RejectLogon
) {
}

void FixGateway::fromApp(
    const FIX::Message& message,
    const FIX::SessionID& sessionId
) EXCEPT(
    FIX::FieldNotFound,
    FIX::IncorrectDataFormat,
    FIX::IncorrectTagValue,
    FIX::UnsupportedMessageType
) {
    try {
        FIX::MessageCracker::crack(message, sessionId);
    } catch (const FIX::UnsupportedMessageType& error) {
        sendBusinessReject(
            sessionId,
            optionalField(message.getHeader(), FIX::FIELD::MsgType),
            "",
            FIX::BusinessRejectReason_UNSUPPORTED_MESSAGE_TYPE,
            error.what()
        );
    }
}

void FixGateway::onMessage(
    const FIX44::NewOrderSingle& message,
    const FIX::SessionID& sessionId
) {
    DecodedFixNewOrder decoded;
    try {
        decoded = converter_.decode(message);
    } catch (const FIX::Exception& error) {
        sendBusinessReject(
            sessionId,
            FIX44::NewOrderSingle::MsgType().getValue(),
            optionalField(message, FIX::FIELD::ClOrdID),
            FIX::BusinessRejectReason_OTHER,
            error.what()
        );
        return;
    }

    InboundCommand inbound;
    try {
        inbound = registry_.prepareNewOrder(sessionId, decoded);
    } catch (const FixRegistryError& error) {
        if (error.code() == FixRegistryErrorCode::DuplicateClOrdId) {
            sendNewOrderRejection(sessionId, decoded, error.what());
        } else {
            sendBusinessReject(
                sessionId,
                FIX44::NewOrderSingle::MsgType().getValue(),
                decoded.clOrdId,
                error.code() == FixRegistryErrorCode::UnknownSession ||
                        error.code() == FixRegistryErrorCode::SessionNotLoggedOn
                    ? FIX::BusinessRejectReason_NOT_AUTHORIZED
                    : FIX::BusinessRejectReason_OTHER,
                error.what()
            );
        }
        return;
    }

    const RequestId requestId = std::get<SubmitOrderCommand>(
        inbound.command
    ).requestId;
    if (!commandQueue_.push(std::move(inbound))) {
        registry_.failRequest(requestId);
        sendNewOrderRejection(
            sessionId,
            decoded,
            "Matching-engine command queue is full"
        );
    }
}

void FixGateway::onMessage(
    FIX44::NewOrderSingle& message,
    const FIX::SessionID& sessionId
) {
    onMessage(
        static_cast<const FIX44::NewOrderSingle&>(message),
        sessionId
    );
}

void FixGateway::onMessage(
    const FIX44::OrderCancelRequest& message,
    const FIX::SessionID& sessionId
) {
    DecodedFixCancel decoded;
    try {
        decoded = converter_.decode(message);
    } catch (const FIX::Exception& error) {
        sendBusinessReject(
            sessionId,
            FIX44::OrderCancelRequest::MsgType().getValue(),
            optionalField(message, FIX::FIELD::ClOrdID),
            FIX::BusinessRejectReason_OTHER,
            error.what()
        );
        return;
    }

    InboundCommand inbound;
    try {
        inbound = registry_.prepareCancel(sessionId, decoded);
    } catch (const FixRegistryError& error) {
        if (error.code() == FixRegistryErrorCode::UnknownSession ||
            error.code() == FixRegistryErrorCode::SessionNotLoggedOn) {
            sendBusinessReject(
                sessionId,
                FIX44::OrderCancelRequest::MsgType().getValue(),
                decoded.clOrdId,
                FIX::BusinessRejectReason_NOT_AUTHORIZED,
                error.what()
            );
        } else {
            sendCancelReject(
                sessionId,
                decoded,
                cancelRejectReason(error.code()),
                error.what()
            );
        }
        return;
    }

    const RequestId requestId = std::get<CancelCommand>(
        inbound.command
    ).requestId;
    if (!commandQueue_.push(std::move(inbound))) {
        registry_.failRequest(requestId);
        sendCancelReject(
            sessionId,
            decoded,
            FixCancelRejectReason::Other,
            "Matching-engine command queue is full"
        );
    }
}

void FixGateway::onMessage(
    FIX44::OrderCancelRequest& message,
    const FIX::SessionID& sessionId
) {
    onMessage(
        static_cast<const FIX44::OrderCancelRequest&>(message),
        sessionId
    );
}

bool FixGateway::processOneReceipt() {
    OutboundReceipt outbound{};
    if (!receiptQueue_.pop(outbound)) {
        return false;
    }

    auto request = registry_.requestContext(outbound.receipt.requestId);
    if (!request.has_value()) {
        throw std::logic_error("Receipt has no FIX request context");
    }
    if (request->clientSessionId != outbound.sessionId ||
        request->clientId != outbound.receipt.clientId) {
        throw std::logic_error("Receipt does not match its FIX request context");
    }

    if (request->kind == FixRequestKind::Submit) {
        handleSubmitReceipt(outbound.receipt, *request);
    } else {
        handleCancelReceipt(outbound.receipt, *request);
    }
    registry_.finishRequest(outbound.receipt.requestId);
    return true;
}

void FixGateway::handleSubmitReceipt(
    const Receipt& receipt,
    const FixRequestContext& request
) {
    auto pendingOrder = registry_.orderContext(request.clientId, request.clOrdId);
    if (!pendingOrder.has_value()) {
        throw std::logic_error("Submission context has no FIX order");
    }

    if (receipt.type == ReceiptType::Rejected) {
        registry_.failRequest(request.requestId);
        sendExecutionReport(
            *pendingOrder,
            request.clOrdId,
            FixOrderStatus::Rejected,
            std::nullopt,
            std::nullopt,
            "Order rejected by matching engine"
        );
        return;
    }
    if (receipt.type != ReceiptType::Accepted) {
        throw std::logic_error("Unexpected submission receipt type");
    }

    FixOrderContext incoming = registry_.associateOrder(
        request.requestId,
        receipt.orderId
    );
    for (const Trade& trade : receipt.orderResult.trades) {
        emitTrade(trade.buyOrderId, trade.quantity, trade.price);
        emitTrade(trade.sellOrderId, trade.quantity, trade.price);
    }

    incoming = *registry_.orderContext(receipt.orderId);
    if (incoming.cumulativeQuantity == incoming.orderQuantity) {
        return;
    }

    if (incoming.orderType == OrderType::Limit &&
        incoming.timeInForce == TimeInForce::GTC) {
        incoming = registry_.setOrderActive(receipt.orderId, true);
        if (receipt.orderResult.trades.empty()) {
            sendExecutionReport(
                incoming,
                incoming.clOrdId,
                FixOrderStatus::New
            );
        }
        return;
    }

    incoming = registry_.setOrderActive(receipt.orderId, false);
    sendExecutionReport(
        incoming,
        incoming.clOrdId,
        FixOrderStatus::Canceled,
        std::nullopt,
        std::nullopt,
        "Unfilled IOC remainder canceled"
    );
}

void FixGateway::handleCancelReceipt(
    const Receipt& receipt,
    const FixRequestContext& request
) {
    auto order = registry_.orderContext(request.clientId, request.origClOrdId);
    if (!order.has_value()) {
        throw std::logic_error("Cancellation context has no original FIX order");
    }

    if (receipt.type == ReceiptType::Canceled) {
        FixOrderContext canceled = registry_.setOrderActive(
            receipt.orderId,
            false
        );
        sendExecutionReport(
            canceled,
            request.clOrdId,
            FixOrderStatus::Canceled,
            std::nullopt,
            std::nullopt,
            "",
            request.origClOrdId
        );
        return;
    }
    if (receipt.type != ReceiptType::Rejected) {
        throw std::logic_error("Unexpected cancellation receipt type");
    }

    FIX44::OrderCancelReject reject = encoder_.encodeCancelReject({
        order->orderId == 0 ? "0" : std::to_string(order->orderId),
        request.clOrdId,
        request.origClOrdId,
        currentStatus(*order),
        FixCancelRejectResponseTo::CancelRequest,
        FixCancelRejectReason::TooLateToCancel,
        "Cancellation rejected by matching engine"
    });
    send(reject, request.fixSessionId);
}

void FixGateway::emitTrade(OrderId orderId, Quantity quantity, Price price) {
    if (!registry_.orderContext(orderId).has_value()) {
        return;
    }

    FixOrderContext order = registry_.recordTrade(orderId, quantity, price);
    sendExecutionReport(
        order,
        order.clOrdId,
        order.cumulativeQuantity == order.orderQuantity
            ? FixOrderStatus::Filled
            : FixOrderStatus::PartiallyFilled,
        quantity,
        price
    );
}

void FixGateway::sendExecutionReport(
    const FixOrderContext& order,
    const std::string& clOrdId,
    FixOrderStatus status,
    std::optional<Quantity> lastQuantity,
    std::optional<Price> lastPrice,
    const std::string& text,
    const std::string& origClOrdId
) {
    FIX44::ExecutionReport report = encoder_.encodeExecutionReport({
        order.orderId == 0 ? "0" : std::to_string(order.orderId),
        clOrdId,
        nextExecId(),
        order.symbol,
        order.side,
        order.orderQuantity,
        order.cumulativeQuantity,
        status == FixOrderStatus::Canceled || status == FixOrderStatus::Rejected
            ? 0
            : order.orderQuantity - order.cumulativeQuantity,
        averagePrice(order),
        lastQuantity,
        lastPrice,
        status,
        text,
        origClOrdId
    });
    send(report, order.fixSessionId);
}

void FixGateway::sendNewOrderRejection(
    const FIX::SessionID& sessionId,
    const DecodedFixNewOrder& decoded,
    const std::string& text
) {
    FixOrderContext order{
        sessionId,
        0,
        0,
        0,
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
    sendExecutionReport(
        order,
        decoded.clOrdId,
        FixOrderStatus::Rejected,
        std::nullopt,
        std::nullopt,
        text
    );
}

void FixGateway::sendCancelReject(
    const FIX::SessionID& sessionId,
    const DecodedFixCancel& decoded,
    FixCancelRejectReason reason,
    const std::string& text
) {
    std::string orderId{"0"};
    FixOrderStatus status = FixOrderStatus::Rejected;
    auto session = registry_.sessionContext(sessionId);
    if (session.has_value()) {
        auto order = registry_.orderContext(
            session->clientId,
            decoded.origClOrdId
        );
        if (order.has_value() && order->fixSessionId == sessionId) {
            orderId = order->orderId == 0
                ? "0"
                : std::to_string(order->orderId);
            status = currentStatus(*order);
        }
    }

    FIX44::OrderCancelReject reject = encoder_.encodeCancelReject({
        orderId,
        decoded.clOrdId,
        decoded.origClOrdId,
        status,
        FixCancelRejectResponseTo::CancelRequest,
        reason,
        text
    });
    send(reject, sessionId);
}

void FixGateway::sendBusinessReject(
    const FIX::SessionID& sessionId,
    const std::string& refMsgType,
    const std::string& referenceId,
    int reason,
    const std::string& text
) {
    FIX44::BusinessMessageReject reject{
        FIX::RefMsgType(refMsgType.empty() ? "?" : refMsgType),
        FIX::BusinessRejectReason(reason)
    };
    if (!referenceId.empty()) {
        reject.set(FIX::BusinessRejectRefID(referenceId));
    }
    if (!text.empty()) {
        reject.set(FIX::Text(text));
    }
    send(reject, sessionId);
}

bool FixGateway::send(FIX::Message& message, const FIX::SessionID& sessionId) {
    std::lock_guard lock(senderMutex_);
    return sender_(message, sessionId);
}

std::string FixGateway::nextExecId() {
    const std::uint64_t value = nextExecId_.fetch_add(
        1,
        std::memory_order_relaxed
    );
    if (value == 0) {
        throw std::overflow_error("FIX ExecID space exhausted");
    }
    return std::to_string(value);
}
