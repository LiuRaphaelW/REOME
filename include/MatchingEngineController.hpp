#pragma once

#include "Match.hpp"
#include "Message.hpp"
#include "Order.hpp"
#include "SpscQueue.hpp"

#include <map>

class MatchingEngineController {
public:
    using CommandQueue = SpscQueue<InboundCommand, 1024>;
    using ReceiptQueue = SpscQueue<OutboundReceipt, 1024>;

    MatchingEngineController(
        CommandQueue& commandQueue,
        ReceiptQueue& receiptQueue
    )
        : commandQueue_(commandQueue),
          receiptQueue_(receiptQueue) {
    }

    OrderResult submitOrder(Order order);
    bool cancelOrder(ClientOrderId clientOrderId, ClientId clientId);
    bool processOneCommand();

private:
    Receipt handleCommand(const Command& command);
    Receipt handleSubmitOrder(const SubmitOrderCommand& command);
    Receipt handleCancelOrder(const CancelCommand& command);
    using ClientOrderKey = std::pair<ClientId, ClientOrderId>;

    OrderId assignOrderId();
    bool resolveActiveOrder(
        ClientId clientId,
        ClientOrderId clientOrderId,
        OrderId& orderId
    );

    OrderBook orderBook_;
    OrderId nextOrderId_{1};
    std::map<ClientOrderKey, OrderId> clientOrderIndex_;
    CommandQueue& commandQueue_;
    ReceiptQueue& receiptQueue_;
    std::optional<OutboundReceipt> pendingReceipt_;
};
