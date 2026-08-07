#pragma once

#include "Order.hpp"
#include <list>
#include <map>
#include <unordered_map>
#include <vector>

class OrderBook {
private:
    using OrderQueue = std::list<Order>;
    
    TradeId nextTradeId_{1};
    struct PriceLevel {
        Price price;
        OrderQueue orders;
    };

    using BidLevels = 
    std::map<Price, PriceLevel, std::greater<Price>>;

    using AskLevels =
    std::map<Price, PriceLevel, std::less<Price>>;

    BidLevels bids_;
    AskLevels asks_;

    struct OrderLocation {
        Side side;
        Price price;
        OrderQueue::iterator orderIterator;
    };

    std::unordered_map<OrderId, OrderLocation> orderIndex_;
    bool addOrder(Order order);
    void matchBuyOrder(Order& incomingOrder, OrderResult& result);
    void matchSellOrder(Order& incomingOrder, OrderResult& result);
    
public:
    OrderResult submitOrder(Order order);
    bool cancelOrder(OrderId orderId);
    bool containsOrder(OrderId orderId) const;
};
