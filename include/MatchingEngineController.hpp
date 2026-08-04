#pragma once

#include "Match.hpp"
#include "Message.hpp"
#include "Order.hpp"
#include "SpscQueue.hpp"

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
    bool cancelOrder(OrderId orderId, ClientId clientId);
    bool processOneCommand();

private:
    Receipt handleCommand(const Command& command);
    Receipt handleSubmitOrder(const SubmitOrderCommand& command);
    Receipt handleCancelOrder(const CancelCommand& command);

    OrderBook orderBook_;
    CommandQueue& commandQueue_;
    ReceiptQueue& receiptQueue_;
};