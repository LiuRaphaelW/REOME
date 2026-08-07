#include "Match.hpp"
#include "Order.hpp"


bool OrderBook::addOrder(Order order) {
    //check to see if this order already exists in the orderIndex_
    if(orderIndex_.find(order.id) != orderIndex_.end()) {
        //order already exists, cannot add it again
        return false;
    }
    OrderQueue& queue = (order.side == Side::Buy) ? bids_[order.price].orders : asks_[order.price].orders;
    queue.push_back(std::move(order));
    auto orderIterator = std::prev(queue.end());

    orderIndex_.emplace(
        orderIterator->id,
        OrderLocation{
            orderIterator->side,
            orderIterator->price,
            orderIterator
        }
    );
    return true;
}

bool OrderBook::cancelOrder(OrderId orderId) {
    auto it = orderIndex_.find(orderId);
    if (it == orderIndex_.end()) {
        return false;
    }
    
    OrderLocation& location = it->second;
    if(location.side == Side::Buy) {
        auto levelIt = bids_.find(location.price);
        levelIt->second.orders.erase(location.orderIterator);

        if(levelIt->second.orders.empty()) {
            bids_.erase(levelIt);
        }
    }
    else {
        auto levelIt = asks_.find(location.price);
        levelIt->second.orders.erase(location.orderIterator);

        if(levelIt->second.orders.empty()) {
            asks_.erase(levelIt);
        }
    }

    orderIndex_.erase(it);
    return true;
}

bool OrderBook::containsOrder(OrderId orderId) const {
    return orderIndex_.contains(orderId);
}

OrderResult OrderBook::submitOrder(Order order) {
    OrderResult result;
    if (orderIndex_.contains(order.id)) {
        return result;
    }

    if (order.side == Side::Buy) {
        matchBuyOrder(order, result);
    }
    else {
        matchSellOrder(order, result);
    }

    if (order.remainingQuantity > 0 &&
        order.type == OrderType::Limit &&
        order.timeInForce == TimeInForce::GTC) {
        addOrder(std::move(order));
    }
    return result;
}

void OrderBook::matchBuyOrder(Order& incomingOrder, OrderResult& result) {
    while(incomingOrder.remainingQuantity > 0 && !asks_.empty()) {
        auto levelIt = asks_.begin();

        if(incomingOrder.type == OrderType::Limit && incomingOrder.price < levelIt->first) {
            break;
        }

        auto& orderQueue = levelIt->second.orders;

        while (incomingOrder.remainingQuantity > 0 && !orderQueue.empty()) {
            Order& restingOrder = orderQueue.front();

            Quantity matchedQuantity = std::min(incomingOrder.remainingQuantity, restingOrder.remainingQuantity);

            Price executedPrice = restingOrder.price;

            incomingOrder.remainingQuantity -= matchedQuantity;
            restingOrder.remainingQuantity -= matchedQuantity;

            result.trades.push_back(Trade{
                nextTradeId_++,
                incomingOrder.id,
                restingOrder.id,
                executedPrice,
                matchedQuantity
            });

            result.executedQuantity += matchedQuantity;
            result.executedNotional += executedPrice * matchedQuantity;

            if (!restingOrder.remainingQuantity) {
                orderIndex_.erase(restingOrder.id);
                orderQueue.pop_front();
            }
        }
        
        if (orderQueue.empty()) {
            asks_.erase(levelIt);
        }
    }
}

void OrderBook::matchSellOrder(Order& incomingOrder, OrderResult& result) {
    while (incomingOrder.remainingQuantity > 0 && !bids_.empty()) {
        auto levelIt = bids_.begin();

        if (incomingOrder.type == OrderType::Limit && incomingOrder.price > levelIt->first) {
            break;
        }
        
        auto& orderQueue = levelIt->second.orders;

        while (incomingOrder.remainingQuantity > 0 && !orderQueue.empty()) {
            Order& restingOrder = orderQueue.front();

            Quantity matchedQuantity = std::min(incomingOrder.remainingQuantity, restingOrder.remainingQuantity);

            Price executedPrice = restingOrder.price;

            incomingOrder.remainingQuantity -= matchedQuantity;
            restingOrder.remainingQuantity -= matchedQuantity;

            result.trades.push_back(Trade{
                nextTradeId_++,
                restingOrder.id,
                incomingOrder.id,
                executedPrice,
                matchedQuantity
            });

            result.executedQuantity += matchedQuantity;
            result.executedNotional += executedPrice * matchedQuantity;

            if(!restingOrder.remainingQuantity) {
                orderIndex_.erase(restingOrder.id);
                orderQueue.pop_front();
            }
        }
        if (orderQueue.empty()) {
            bids_.erase(levelIt);
        }
    }
}
