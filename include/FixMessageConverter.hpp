#pragma once

#include "Order.hpp"

#include <fix44/NewOrderSingle.h>
#include <fix44/OrderCancelRequest.h>

#include <cstdint>
#include <string>

struct FixMessageConverterConfig {
    std::string symbol{"REOME"};
    std::int64_t priceScale{100};
};

struct DecodedFixNewOrder {
    std::string clOrdId;
    std::string symbol;
    Side side;
    Price price;
    Quantity quantity;
    OrderType orderType;
    TimeInForce timeInForce;
};

struct DecodedFixCancel {
    std::string clOrdId;
    std::string origClOrdId;
    std::string symbol;
    Side side;
};

class FixMessageConverter {
public:
    explicit FixMessageConverter(FixMessageConverterConfig config = {});

    DecodedFixNewOrder decode(const FIX44::NewOrderSingle& message) const;
    DecodedFixCancel decode(const FIX44::OrderCancelRequest& message) const;

private:
    Price toEnginePrice(double price) const;

    FixMessageConverterConfig config_;
};
