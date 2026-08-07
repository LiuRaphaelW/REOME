# pragma once
#include <cstdint>
#include <vector>

//use only integral types for the matching engine
//to avoid floating point precision issues

using OrderId = uint64_t;
using ClientOrderId = uint64_t;
using ClientId = uint64_t;
using Price = std::int64_t;
using Quantity = std::uint64_t;

enum class Side : uint8_t {
    Buy,
    Sell
};

enum class TimeInForce : std::uint8_t {
    GTC, //Good till cancelled
    IOC  //Immediate or cancel
};

enum class OrderType : std::uint8_t {
    Limit,
    Market
};

struct Order {
    OrderId id;
    ClientOrderId clientOrderId;
    ClientId clientId;
    Price price;
    OrderType type;
    Quantity originalQuantity;
    Quantity remainingQuantity;
    Side side;
    TimeInForce timeInForce;
};

//-------------------------------------------------------------------------------------------------
// Trade structs, for receipts and successful trade transactions

using TradeId = uint64_t;

struct Trade {
    TradeId id;
    OrderId buyOrderId;
    OrderId sellOrderId;
    Price price;
    Quantity quantity;
};

struct OrderResult {
    std::vector<Trade> trades;
    Quantity executedQuantity{0};
    std::uint64_t executedNotional{0};

    [[nodiscard]] double averagePrice() const {
        if (executedQuantity == 0) {
            return 0.0;
        }
        return static_cast<double>(executedNotional) / static_cast<double>(executedQuantity);
    }
};
