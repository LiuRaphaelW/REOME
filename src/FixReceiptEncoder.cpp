#include "FixReceiptEncoder.hpp"

#include <Fields.h>
#include <FixValues.h>

#include <cmath>
#include <stdexcept>
#include <utility>

namespace {
constexpr Quantity MaxExactlyRepresentableInteger = 1ULL << 53;

struct FixStatusFields {
    char execType;
    char orderStatus;
    bool trade;
};

FixStatusFields statusFields(FixOrderStatus status) {
    switch (status) {
        case FixOrderStatus::New:
            return {FIX::ExecType_NEW, FIX::OrdStatus_NEW, false};
        case FixOrderStatus::Rejected:
            return {FIX::ExecType_REJECTED, FIX::OrdStatus_REJECTED, false};
        case FixOrderStatus::PartiallyFilled:
            return {
                FIX::ExecType_TRADE,
                FIX::OrdStatus_PARTIALLY_FILLED,
                true
            };
        case FixOrderStatus::Filled:
            return {FIX::ExecType_TRADE, FIX::OrdStatus_FILLED, true};
        case FixOrderStatus::Canceled:
            return {FIX::ExecType_CANCELED, FIX::OrdStatus_CANCELED, false};
    }
    throw std::invalid_argument("Unsupported FIX order status");
}

char cancelResponseTo(FixCancelRejectResponseTo responseTo) {
    switch (responseTo) {
        case FixCancelRejectResponseTo::CancelRequest:
            return FIX::CxlRejResponseTo_ORDER_CANCEL_REQUEST;
        case FixCancelRejectResponseTo::CancelReplaceRequest:
            return FIX::CxlRejResponseTo_ORDER_CANCEL_REPLACE_REQUEST;
    }
    throw std::invalid_argument("Unsupported cancel-reject response type");
}

int cancelReason(FixCancelRejectReason reason) {
    switch (reason) {
        case FixCancelRejectReason::TooLateToCancel:
            return FIX::CxlRejReason_TOO_LATE_TO_CANCEL;
        case FixCancelRejectReason::UnknownOrder:
            return FIX::CxlRejReason_UNKNOWN_ORDER;
        case FixCancelRejectReason::BrokerCredit:
            return FIX::CxlRejReason_BROKER_CREDIT;
        case FixCancelRejectReason::OrderAlreadyPending:
            return FIX::CxlRejReason_ORDER_ALREADY_IN_PENDING_STATUS;
        case FixCancelRejectReason::DuplicateClOrdId:
            return FIX::CxlRejReason_DUPLICATE_CL_ORD_ID;
        case FixCancelRejectReason::Other:
            return FIX::CxlRejReason_OTHER;
    }
    throw std::invalid_argument("Unsupported cancel-reject reason");
}

FIX::Side fixSide(Side side) {
    return FIX::Side(side == Side::Buy ? FIX::Side_BUY : FIX::Side_SELL);
}

void requireIdentifier(const std::string& value, const char* name) {
    if (value.empty()) {
        throw std::invalid_argument(std::string{name} + " must not be empty");
    }
}

void validateQuantities(const FixExecutionReportData& data) {
    if (data.orderQuantity == 0 ||
        data.cumulativeQuantity > data.orderQuantity) {
        throw std::invalid_argument("Invalid execution-report quantities");
    }

    switch (data.status) {
        case FixOrderStatus::New:
            if (data.cumulativeQuantity != 0 ||
                data.leavesQuantity != data.orderQuantity) {
                throw std::invalid_argument("Invalid new-order quantities");
            }
            break;
        case FixOrderStatus::Rejected:
            if (data.cumulativeQuantity != 0 || data.leavesQuantity != 0) {
                throw std::invalid_argument("Invalid rejected-order quantities");
            }
            break;
        case FixOrderStatus::PartiallyFilled:
            if (data.cumulativeQuantity == 0 || data.leavesQuantity == 0 ||
                data.leavesQuantity !=
                    data.orderQuantity - data.cumulativeQuantity) {
                throw std::invalid_argument("Invalid partial-fill quantities");
            }
            break;
        case FixOrderStatus::Filled:
            if (data.cumulativeQuantity != data.orderQuantity ||
                data.leavesQuantity != 0) {
                throw std::invalid_argument("Invalid filled-order quantities");
            }
            break;
        case FixOrderStatus::Canceled:
            if (data.leavesQuantity != 0) {
                throw std::invalid_argument("Invalid canceled-order quantities");
            }
            break;
    }
}
}

FixReceiptEncoder::FixReceiptEncoder(FixReceiptEncoderConfig config)
    : config_(std::move(config)) {
    if (config_.priceScale <= 0 ||
        static_cast<std::uint64_t>(config_.priceScale) >
            MaxExactlyRepresentableInteger) {
        throw std::invalid_argument(
            "FIX price scale must be positive and safely representable"
        );
    }
}

FIX44::ExecutionReport FixReceiptEncoder::encodeExecutionReport(
    const FixExecutionReportData& data
) const {
    requireIdentifier(data.orderId, "OrderID");
    requireIdentifier(data.clOrdId, "ClOrdID");
    requireIdentifier(data.execId, "ExecID");
    requireIdentifier(data.symbol, "Symbol");
    validateQuantities(data);

    const FixStatusFields fields = statusFields(data.status);
    const bool hasLastQuantity = data.lastQuantity.has_value();
    const bool hasLastPrice = data.lastPrice.has_value();
    if ((fields.trade && !(hasLastQuantity && hasLastPrice)) ||
        (!fields.trade && (hasLastQuantity || hasLastPrice))) {
        throw std::invalid_argument(
            "LastQty and LastPx are required only for trade reports"
        );
    }
    if (fields.trade &&
        (*data.lastQuantity == 0 ||
         *data.lastQuantity > data.cumulativeQuantity)) {
        throw std::invalid_argument("Invalid LastQty");
    }
    if ((data.cumulativeQuantity == 0 && data.averagePrice != 0) ||
        (data.cumulativeQuantity > 0 && data.averagePrice <= 0)) {
        throw std::invalid_argument("AvgPx is inconsistent with CumQty");
    }

    FIX44::ExecutionReport report(
        FIX::OrderID(data.orderId),
        FIX::ExecID(data.execId),
        FIX::ExecType(fields.execType),
        FIX::OrdStatus(fields.orderStatus),
        fixSide(data.side),
        FIX::LeavesQty(toFixQuantity(data.leavesQuantity)),
        FIX::CumQty(toFixQuantity(data.cumulativeQuantity)),
        FIX::AvgPx(toFixPrice(data.averagePrice, true))
    );
    report.set(FIX::ClOrdID(data.clOrdId));
    if (!data.origClOrdId.empty()) {
        report.set(FIX::OrigClOrdID(data.origClOrdId));
    }
    report.set(FIX::Symbol(data.symbol));
    report.set(FIX::OrderQty(toFixQuantity(data.orderQuantity)));

    if (fields.trade) {
        report.set(FIX::LastQty(toFixQuantity(*data.lastQuantity)));
        report.set(FIX::LastPx(toFixPrice(*data.lastPrice, false)));
    }
    if (!data.text.empty()) {
        report.set(FIX::Text(data.text));
    }
    return report;
}

FIX44::OrderCancelReject FixReceiptEncoder::encodeCancelReject(
    const FixCancelRejectData& data
) const {
    requireIdentifier(data.orderId, "OrderID");
    requireIdentifier(data.clOrdId, "ClOrdID");
    requireIdentifier(data.origClOrdId, "OrigClOrdID");

    FIX44::OrderCancelReject reject(
        FIX::OrderID(data.orderId),
        FIX::ClOrdID(data.clOrdId),
        FIX::OrigClOrdID(data.origClOrdId),
        FIX::OrdStatus(statusFields(data.status).orderStatus),
        FIX::CxlRejResponseTo(cancelResponseTo(data.responseTo))
    );
    reject.set(FIX::CxlRejReason(cancelReason(data.reason)));
    if (!data.text.empty()) {
        reject.set(FIX::Text(data.text));
    }
    return reject;
}

double FixReceiptEncoder::toFixPrice(Price price, bool allowZero) const {
    if (price < 0 || (!allowZero && price == 0) ||
        static_cast<std::uint64_t>(price) > MaxExactlyRepresentableInteger) {
        throw std::invalid_argument("Price cannot be represented safely in FIX");
    }
    const double converted = static_cast<double>(price) /
                             static_cast<double>(config_.priceScale);
    if (!std::isfinite(converted)) {
        throw std::invalid_argument("Price cannot be represented safely in FIX");
    }
    return converted;
}

double FixReceiptEncoder::toFixQuantity(Quantity quantity) {
    if (quantity > MaxExactlyRepresentableInteger) {
        throw std::invalid_argument("Quantity cannot be represented safely in FIX");
    }
    return static_cast<double>(quantity);
}
