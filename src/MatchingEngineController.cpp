#include "MatchingEngineController.hpp"

#include <utility>
#include <variant>

OrderResult MatchingEngineController::submitOrder(Order order) {
    OrderId ignored{};
    if (resolveActiveOrder(order.clientId, order.clientOrderId, ignored)) {
        return OrderResult{};
    }

    order.id = assignOrderId();
    const ClientOrderKey key{order.clientId, order.clientOrderId};
    const OrderId orderId = order.id;
    OrderResult result = orderBook_.submitOrder(std::move(order));
    if (orderBook_.containsOrder(orderId)) {
        clientOrderIndex_[key] = orderId;
    }

    return result;
}

bool MatchingEngineController::cancelOrder(
    ClientOrderId clientOrderId,
    ClientId clientId
) {
    OrderId orderId{};
    if (!resolveActiveOrder(clientId, clientOrderId, orderId)) {
        return false;
    }

    const bool canceled = orderBook_.cancelOrder(orderId);
    clientOrderIndex_.erase(ClientOrderKey{clientId, clientOrderId});
    return canceled;
}

OrderId MatchingEngineController::assignOrderId() {
    return nextOrderId_++;
}

bool MatchingEngineController::resolveActiveOrder(
    ClientId clientId,
    ClientOrderId clientOrderId,
    OrderId& orderId
) {
    const ClientOrderKey key{clientId, clientOrderId};
    auto location = clientOrderIndex_.find(key);
    if (location == clientOrderIndex_.end()) {
        return false;
    }

    if (!orderBook_.containsOrder(location->second)) {
        clientOrderIndex_.erase(location);
        return false;
    }

    orderId = location->second;
    return true;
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
    OrderId existingOrderId{};
    if (resolveActiveOrder(
            command.order.clientId,
            command.order.clientOrderId,
            existingOrderId
        )) {
        return Receipt{
            ReceiptType::Rejected,
            command.requestId,
            command.order.clientId,
            existingOrderId,
            command.order.clientOrderId,
            OrderResult{}
        };
    }

    Order order = command.order;
    order.id = assignOrderId();
    const OrderId orderId = order.id;
    OrderResult result = orderBook_.submitOrder(std::move(order));

    if (orderBook_.containsOrder(orderId)) {
        clientOrderIndex_[ClientOrderKey{
            command.order.clientId,
            command.order.clientOrderId
        }] = orderId;
    }

    return Receipt{
        ReceiptType::Accepted,
        command.requestId,
        command.order.clientId,
        orderId,
        command.order.clientOrderId,
        std::move(result)
    };
}

Receipt MatchingEngineController::handleCancelOrder(
    const CancelCommand& command
) {
    OrderId orderId{};
    const bool canceled = resolveActiveOrder(
        command.clientId,
        command.clientOrderId,
        orderId
    ) && orderBook_.cancelOrder(orderId);

    if (!canceled) {
        return Receipt{
            ReceiptType::Rejected,
            command.requestId,
            command.clientId,
            0,
            command.clientOrderId,
            OrderResult{}
        };
    }

    clientOrderIndex_.erase(ClientOrderKey{
        command.clientId,
        command.clientOrderId
    });

    return Receipt{
        ReceiptType::Canceled,
        command.requestId,
        command.clientId,
        orderId,
        command.clientOrderId,
        OrderResult{}
    };
}

bool MatchingEngineController::processOneCommand() {
    InboundCommand inbound{};

    if (pendingReceipt_) {
        if (!receiptQueue_.push(*pendingReceipt_)) {
            return false; 
        }

        pendingReceipt_.reset();
    }

    if (!commandQueue_.pop(inbound)) {
        return false;
    }

    Receipt receipt = handleCommand(inbound.command);

    OutboundReceipt outbound{
        inbound.sessionId,
        std::move(receipt)
    };

    if (!receiptQueue_.push(outbound)) {
        pendingReceipt_ = std::move(outbound);
        return false;
    }

    return true;
}
