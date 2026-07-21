#pragma once

#include "Order.hpp"
#include "Message.hpp"
#include "Match.hpp"
#include "SpscQueue.hpp"


class MatchingEngineController{
private:
    OrderBook orderBook_;

    Receipt handleCommand(const Command& command);
    Receipt handleSubmitOrder(const SubmitOrderCommand& command);
    Receipt handleCancelOrder(const CancelCommand& command);

    SpscQueue<Command, 1024>& commandQueue_;
    SpscQueue<Receipt, 1024>& receiptQueue_;

public:
    MatchingEngineController(SpscQueue<Command, 1024>& commandQueue,
                             SpscQueue<Receipt, 1024>& receiptQueue):
                             commandQueue_(commandQueue),
                             receiptQueue_(receiptQueue){}
    OrderResult submitOrder(Order order);
    bool cancelOrder(OrderId orderId, ClientId clientId);
    bool processOneCommand();

};