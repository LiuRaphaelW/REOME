#include "FixReceiptEncoder.hpp"

#include <Fields.h>
#include <FixValues.h>

#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
FixExecutionReportData newOrderData() {
    return FixExecutionReportData{
        "42",
        "CLIENT-ORDER-A",
        "EXEC-A",
        "REOME",
        Side::Buy,
        10,
        0,
        10,
        0,
        std::nullopt,
        std::nullopt,
        FixOrderStatus::New,
        "",
        ""
    };
}

FixExecutionReportData partialFillData() {
    FixExecutionReportData data = newOrderData();
    data.cumulativeQuantity = 4;
    data.leavesQuantity = 6;
    data.averagePrice = 10025;
    data.lastQuantity = 4;
    data.lastPrice = 10025;
    data.status = FixOrderStatus::PartiallyFilled;
    return data;
}

template<typename Function>
void assertInvalid(Function function) {
    bool threw = false;
    try {
        function();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

void assertNear(double actual, double expected) {
    assert(std::abs(actual - expected) < 0.000001);
}

void assertQuantities(
    const FIX44::ExecutionReport& report,
    double order,
    double cumulative,
    double leaves,
    double average
) {
    FIX::OrderQty orderQuantity;
    FIX::CumQty cumulativeQuantity;
    FIX::LeavesQty leavesQuantity;
    FIX::AvgPx averagePrice;
    report.get(orderQuantity);
    report.get(cumulativeQuantity);
    report.get(leavesQuantity);
    report.get(averagePrice);
    assertNear(orderQuantity.getValue(), order);
    assertNear(cumulativeQuantity.getValue(), cumulative);
    assertNear(leavesQuantity.getValue(), leaves);
    assertNear(averagePrice.getValue(), average);
}

void testNewOrderReport() {
    FixReceiptEncoder encoder;
    FIX44::ExecutionReport report = encoder.encodeExecutionReport(
        newOrderData()
    );

    assert(report.getField(FIX::FIELD::OrderID) == "42");
    assert(report.getField(FIX::FIELD::ClOrdID) == "CLIENT-ORDER-A");
    assert(report.getField(FIX::FIELD::ExecID) == "EXEC-A");
    assert(report.getField(FIX::FIELD::Symbol) == "REOME");
    assert(report.getField(FIX::FIELD::Side) == "1");
    assert(report.getField(FIX::FIELD::ExecType) == "0");
    assert(report.getField(FIX::FIELD::OrdStatus) == "0");
    assertQuantities(report, 10, 0, 10, 0);
    assert(!report.isSetField(FIX::FIELD::LastQty));
    assert(!report.isSetField(FIX::FIELD::LastPx));
}

void testRejectedOrderReport() {
    FixReceiptEncoder encoder;
    FixExecutionReportData data = newOrderData();
    data.leavesQuantity = 0;
    data.status = FixOrderStatus::Rejected;
    data.text = "Order rejected";

    FIX44::ExecutionReport report = encoder.encodeExecutionReport(data);
    assert(report.getField(FIX::FIELD::ExecType) == "8");
    assert(report.getField(FIX::FIELD::OrdStatus) == "8");
    assert(report.getField(FIX::FIELD::Text) == "Order rejected");
    assertQuantities(report, 10, 0, 0, 0);
}

void testPartialFillReport() {
    FixReceiptEncoder encoder;
    FIX44::ExecutionReport report = encoder.encodeExecutionReport(
        partialFillData()
    );

    assert(report.getField(FIX::FIELD::ExecType) == "F");
    assert(report.getField(FIX::FIELD::OrdStatus) == "1");
    assertQuantities(report, 10, 4, 6, 100.25);

    FIX::LastQty lastQuantity;
    FIX::LastPx lastPrice;
    report.get(lastQuantity);
    report.get(lastPrice);
    assertNear(lastQuantity.getValue(), 4);
    assertNear(lastPrice.getValue(), 100.25);
}

void testFilledOrderReport() {
    FixReceiptEncoder encoder;
    FixExecutionReportData data = partialFillData();
    data.cumulativeQuantity = 10;
    data.leavesQuantity = 0;
    data.averagePrice = 10020;
    data.lastQuantity = 6;
    data.lastPrice = 10015;
    data.status = FixOrderStatus::Filled;

    FIX44::ExecutionReport report = encoder.encodeExecutionReport(data);
    assert(report.getField(FIX::FIELD::ExecType) == "F");
    assert(report.getField(FIX::FIELD::OrdStatus) == "2");
    assertQuantities(report, 10, 10, 0, 100.20);

    FIX::LastQty lastQuantity;
    FIX::LastPx lastPrice;
    report.get(lastQuantity);
    report.get(lastPrice);
    assertNear(lastQuantity.getValue(), 6);
    assertNear(lastPrice.getValue(), 100.15);
}

void testCanceledOrderReport() {
    FixReceiptEncoder encoder;
    FixExecutionReportData data = partialFillData();
    data.leavesQuantity = 0;
    data.lastQuantity.reset();
    data.lastPrice.reset();
    data.status = FixOrderStatus::Canceled;
    data.origClOrdId = "ORIGINAL-A";

    FIX44::ExecutionReport report = encoder.encodeExecutionReport(data);
    assert(report.getField(FIX::FIELD::ExecType) == "4");
    assert(report.getField(FIX::FIELD::OrdStatus) == "4");
    assertQuantities(report, 10, 4, 0, 100.25);
    assert(!report.isSetField(FIX::FIELD::LastQty));
    assert(!report.isSetField(FIX::FIELD::LastPx));
    assert(report.getField(FIX::FIELD::OrigClOrdID) == "ORIGINAL-A");
}

void testCancelReject() {
    FixReceiptEncoder encoder;
    FIX44::OrderCancelReject reject = encoder.encodeCancelReject({
        "42",
        "CANCEL-A",
        "CLIENT-ORDER-A",
        FixOrderStatus::PartiallyFilled,
        FixCancelRejectResponseTo::CancelRequest,
        FixCancelRejectReason::TooLateToCancel,
        "Too late to cancel"
    });

    assert(reject.getField(FIX::FIELD::OrderID) == "42");
    assert(reject.getField(FIX::FIELD::ClOrdID) == "CANCEL-A");
    assert(reject.getField(FIX::FIELD::OrigClOrdID) == "CLIENT-ORDER-A");
    assert(reject.getField(FIX::FIELD::OrdStatus) == "1");
    assert(reject.getField(FIX::FIELD::CxlRejResponseTo) == "1");
    assert(reject.getField(FIX::FIELD::CxlRejReason) == "0");
    assert(reject.getField(FIX::FIELD::Text) == "Too late to cancel");
}

void testCustomPriceScale() {
    FixReceiptEncoder encoder(FixReceiptEncoderConfig{1000});
    FixExecutionReportData data = partialFillData();
    data.averagePrice = 10025;
    data.lastPrice = 10050;
    FIX44::ExecutionReport report = encoder.encodeExecutionReport(data);

    FIX::AvgPx averagePrice;
    FIX::LastPx lastPrice;
    report.get(averagePrice);
    report.get(lastPrice);
    assertNear(averagePrice.getValue(), 10.025);
    assertNear(lastPrice.getValue(), 10.05);
}

void testEmptyRequiredIdentifiers() {
    FixReceiptEncoder encoder;
    FixExecutionReportData data = newOrderData();

    data.orderId.clear();
    assertInvalid([&] { encoder.encodeExecutionReport(data); });
    data = newOrderData();
    data.clOrdId.clear();
    assertInvalid([&] { encoder.encodeExecutionReport(data); });
    data = newOrderData();
    data.execId.clear();
    assertInvalid([&] { encoder.encodeExecutionReport(data); });
    data = newOrderData();
    data.symbol.clear();
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    FixCancelRejectData cancel{
        "42",
        "CANCEL-A",
        "CLIENT-ORDER-A",
        FixOrderStatus::New,
        FixCancelRejectResponseTo::CancelRequest,
        FixCancelRejectReason::UnknownOrder,
        ""
    };
    cancel.origClOrdId.clear();
    assertInvalid([&] { encoder.encodeCancelReject(cancel); });
}

void testInconsistentQuantities() {
    FixReceiptEncoder encoder;
    FixExecutionReportData data = newOrderData();
    data.cumulativeQuantity = 11;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = newOrderData();
    data.leavesQuantity = 9;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.leavesQuantity = 5;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.status = FixOrderStatus::Filled;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.lastQuantity.reset();
    data.lastPrice.reset();
    data.status = FixOrderStatus::Canceled;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });
}

void testInvalidStateSpecificFields() {
    FixReceiptEncoder encoder;
    FixExecutionReportData data = partialFillData();
    data.lastQuantity.reset();
    data.lastPrice.reset();
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = newOrderData();
    data.lastQuantity = 1;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.lastQuantity = 0;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = newOrderData();
    data.averagePrice = 10025;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.averagePrice = 0;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.lastPrice = -1;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = newOrderData();
    data.orderQuantity = (1ULL << 53) + 1;
    data.leavesQuantity = data.orderQuantity;
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    data = partialFillData();
    data.averagePrice = static_cast<Price>((1ULL << 53) + 1);
    assertInvalid([&] { encoder.encodeExecutionReport(data); });

    assertInvalid([] {
        FixReceiptEncoder encoder(FixReceiptEncoderConfig{0});
    });
    assertInvalid([] {
        FixReceiptEncoder encoder(FixReceiptEncoderConfig{-1});
    });
}
}

int main() {
    testNewOrderReport();
    testRejectedOrderReport();
    testPartialFillReport();
    testFilledOrderReport();
    testCanceledOrderReport();
    testCancelReject();
    testCustomPriceScale();
    testEmptyRequiredIdentifiers();
    testInconsistentQuantities();
    testInvalidStateSpecificFields();

    std::cout << "All FIX receipt encoder tests passed.\n";
}
