#include "MatchingEngineController.hpp"

#include <utility>
#include <variant>

OrderResult MatchingEngineController::submitOrder(Order order) {
    return orderBook_.submitOrder(std::move(order));
}

bool MatchingEngineController::cancelOrder(OrderId orderId, ClientId clientId) {
    (void)clientId;
    return orderBook_.cancelOrder(orderId);
}

Receipt MatchingEngineController::handleCommand(const Command& command) {
    if (std::holds_alternative<SubmitOrderCommand>(command)) {
        return handleSubmitOrder(std::get<SubmitOrderCommand>(command));
    }

    return handleCancelOrder(std::get<CancelCommand>(command));
}

Receipt MatchingEngineController::handleSubmitOrder(
    const SubmitOrderCommand& command
) {
    OrderResult result = orderBook_.submitOrder(command.order);

    return Receipt{
        ReceiptType::Accepted,
        command.requestId,
        command.order.clientId,
        command.order.id,
        std::move(result)
    };
}

Receipt MatchingEngineController::handleCancelOrder(
    const CancelCommand& command
) {
    const bool canceled = orderBook_.cancelOrder(command.orderId);

    if (!canceled) {
        return Receipt{
            ReceiptType::Rejected,
            command.requestId,
            command.clientId,
            command.orderId,
            OrderResult{}
        };
    }

    return Receipt{
        ReceiptType::Canceled,
        command.requestId,
        command.clientId,
        command.orderId,
        OrderResult{}
    };
}

bool MatchingEngineController::processOneCommand() {
    InboundCommand inbound{};

    if (!commandQueue_.pop(inbound)) {
        return false;
    }

    Receipt receipt = handleCommand(inbound.command);

    OutboundReceipt outbound{
        inbound.sessionId,
        std::move(receipt)
    };

    if (!receiptQueue_.push(std::move(outbound))) {
        return false;
    }

    return true;
}