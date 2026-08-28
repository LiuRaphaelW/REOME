#pragma once

#include "Order.hpp"

#include <fix44/ExecutionReport.h>
#include <fix44/OrderCancelReject.h>

#include <cstdint>
#include <optional>
#include <string>

enum class FixOrderStatus {
    New,
    Rejected,
    PartiallyFilled,
    Filled,
    Canceled
};

enum class FixCancelRejectResponseTo {
    CancelRequest,
    CancelReplaceRequest
};

enum class FixCancelRejectReason {
    TooLateToCancel,
    UnknownOrder,
    BrokerCredit,
    OrderAlreadyPending,
    DuplicateClOrdId,
    Other
};

struct FixExecutionReportData {
    std::string orderId;
    std::string clOrdId;
    std::string execId;
    std::string symbol;
    Side side;
    Quantity orderQuantity;
    Quantity cumulativeQuantity;
    Quantity leavesQuantity;
    Price averagePrice;
    std::optional<Quantity> lastQuantity;
    std::optional<Price> lastPrice;
    FixOrderStatus status;
    std::string text;
    std::string origClOrdId;
};

struct FixCancelRejectData {
    std::string orderId;
    std::string clOrdId;
    std::string origClOrdId;
    FixOrderStatus status;
    FixCancelRejectResponseTo responseTo;
    FixCancelRejectReason reason;
    std::string text;
};

struct FixReceiptEncoderConfig {
    std::int64_t priceScale{100};
};

class FixReceiptEncoder {
public:
    explicit FixReceiptEncoder(FixReceiptEncoderConfig config = {});

    FIX44::ExecutionReport encodeExecutionReport(
        const FixExecutionReportData& data
    ) const;
    FIX44::OrderCancelReject encodeCancelReject(
        const FixCancelRejectData& data
    ) const;

private:
    double toFixPrice(Price price, bool allowZero) const;
    static double toFixQuantity(Quantity quantity);

    FixReceiptEncoderConfig config_;
};
