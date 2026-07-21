#pragma once

#include "Order.hpp"
#include <variant>


using RequestId = std::uint64_t;


enum class CommandType {
    Submit,
    Cancel
};

struct SubmitOrderCommand {
    RequestId requestId;
    Order order;
    ClientId clientId;
};

struct CancelCommand {
    RequestId requestId;
    OrderId orderId;
    ClientId clientId;
};

enum class ReceiptType {
    Accepted,
    Rejected,
    Trade,
    Canceled
};

struct Receipt {
    ReceiptType type;
    RequestId requestId;
    ClientId clientId;
    OrderId orderId;
    OrderResult orderResult;
};


using Command = std::variant<SubmitOrderCommand, CancelCommand>;
