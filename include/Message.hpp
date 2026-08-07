#pragma once

#include "Order.hpp"

#include <cstdint>
#include <variant>

using RequestId = std::uint64_t;
using ClientSessionId = std::uint64_t;

enum class CommandType {
    Submit,
    Cancel
};

struct SubmitOrderCommand {
    RequestId requestId;
    Order order;
};

struct CancelCommand {
    RequestId requestId;
    ClientOrderId clientOrderId;
    ClientId clientId;
};

using Command = std::variant<SubmitOrderCommand, CancelCommand>;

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
    ClientOrderId clientOrderId;
    OrderResult orderResult;
};

struct InboundCommand {
    ClientSessionId sessionId;
    Command command;
};

struct OutboundReceipt {
    ClientSessionId sessionId;
    Receipt receipt;
};
