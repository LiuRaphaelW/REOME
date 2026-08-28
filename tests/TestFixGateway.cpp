#include "FixGateway.hpp"

#include <Fields.h>
#include <FixValues.h>

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {
struct SentMessage {
    FIX::Message message;
    FIX::SessionID sessionId;
};

FIX::SessionID sessionId(const std::string& target) {
    return FIX::SessionID{"FIX.4.4", "REOME", target};
}

FIX44::NewOrderSingle makeOrder(
    const std::string& clOrdId,
    Side side,
    double price,
    double quantity,
    char orderType = FIX::OrdType_LIMIT,
    char timeInForce = FIX::TimeInForce_GOOD_TILL_CANCEL,
    const std::string& symbol = "REOME"
) {
    FIX44::NewOrderSingle message{
        FIX::ClOrdID(clOrdId),
        FIX::Side(side == Side::Buy ? FIX::Side_BUY : FIX::Side_SELL),
        FIX::TransactTime{},
        FIX::OrdType(orderType)
    };
    message.set(FIX::Symbol(symbol));
    message.set(FIX::OrderQty(quantity));
    message.set(FIX::TimeInForce(timeInForce));
    if (orderType == FIX::OrdType_LIMIT) {
        message.set(FIX::Price(price));
    }
    return message;
}

FIX44::OrderCancelRequest makeCancel(
    const std::string& clOrdId,
    const std::string& origClOrdId,
    Side side = Side::Buy,
    const std::string& symbol = "REOME"
) {
    FIX44::OrderCancelRequest message{
        FIX::OrigClOrdID(origClOrdId),
        FIX::ClOrdID(clOrdId),
        FIX::Side(side == Side::Buy ? FIX::Side_BUY : FIX::Side_SELL),
        FIX::TransactTime{}
    };
    message.set(FIX::Symbol(symbol));
    return message;
}

double number(const FIX::Message& message, int field) {
    return std::stod(message.getField(field));
}

void assertNear(double actual, double expected) {
    assert(std::abs(actual - expected) < 0.000001);
}

struct Fixture {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;
    FixSessionRegistry registry;
    MatchingEngineController controller;
    std::vector<SentMessage> sent;
    FixGateway gateway;
    FIX::SessionID firstSession{sessionId("CLIENT1")};
    FIX::SessionID secondSession{sessionId("CLIENT2")};

    Fixture()
        : controller(commandQueue, receiptQueue),
          gateway(
              commandQueue,
              receiptQueue,
              registry,
              FixMessageConverter{},
              FixReceiptEncoder{},
              [this](FIX::Message& message, const FIX::SessionID& session) {
                  sent.push_back(SentMessage{message, session});
                  return true;
              }
          ) {
        registry.registerSession(firstSession, 101, 1001);
        registry.registerSession(secondSession, 202, 2002);
        gateway.onLogon(firstSession);
        gateway.onLogon(secondSession);
    }

    void processCommandAndReceipt() {
        assert(controller.processOneCommand());
        assert(gateway.processOneReceipt());
    }
};

const FIX::Message& findByClOrdId(
    const std::vector<SentMessage>& sent,
    const std::string& clOrdId
) {
    for (const SentMessage& candidate : sent) {
        if (candidate.message.isSetField(FIX::FIELD::ClOrdID) &&
            candidate.message.getField(FIX::FIELD::ClOrdID) == clOrdId) {
            return candidate.message;
        }
    }
    assert(false);
    return sent.front().message;
}

void testNewOrderTraversesGatewayAndController() {
    Fixture fixture;
    FIX44::NewOrderSingle message = makeOrder(
        "BUY-1",
        Side::Buy,
        100.25,
        7
    );
    fixture.gateway.fromApp(message, fixture.firstSession);

    InboundCommand inbound{};
    assert(fixture.commandQueue.pop(inbound));
    assert(inbound.sessionId == 101);
    const auto& submit = std::get<SubmitOrderCommand>(inbound.command);
    assert(submit.requestId != 0);
    assert(submit.order.id == 0);
    assert(submit.order.clientId == 1001);
    assert(submit.order.clientOrderId != 0);
    assert(submit.order.price == 10025);
    assert(submit.order.originalQuantity == 7);
    assert(submit.order.side == Side::Buy);
    assert(submit.order.type == OrderType::Limit);
    assert(submit.order.timeInForce == TimeInForce::GTC);
    assert(fixture.commandQueue.push(std::move(inbound)));

    fixture.processCommandAndReceipt();
    assert(fixture.sent.size() == 1);
    const FIX::Message& report = fixture.sent[0].message;
    assert(fixture.sent[0].sessionId == fixture.firstSession);
    assert(report.getHeader().getField(FIX::FIELD::MsgType) == "8");
    assert(report.getField(FIX::FIELD::ClOrdID) == "BUY-1");
    assert(report.getField(FIX::FIELD::OrderID) == "1");
    assert(report.getField(FIX::FIELD::ExecType) == "0");
    assert(report.getField(FIX::FIELD::OrdStatus) == "0");
    assertNear(number(report, FIX::FIELD::OrderQty), 7);
    assertNear(number(report, FIX::FIELD::CumQty), 0);
    assertNear(number(report, FIX::FIELD::LeavesQty), 7);
}

void testCrossingOrdersProduceBothFillReports() {
    Fixture fixture;
    fixture.gateway.onMessage(
        makeOrder("SELL-1", Side::Sell, 100.25, 5),
        fixture.firstSession
    );
    fixture.processCommandAndReceipt();
    fixture.sent.clear();

    fixture.gateway.onMessage(
        makeOrder("BUY-1", Side::Buy, 100.25, 5),
        fixture.secondSession
    );
    fixture.processCommandAndReceipt();

    assert(fixture.sent.size() == 2);
    const FIX::Message& buy = findByClOrdId(fixture.sent, "BUY-1");
    const FIX::Message& sell = findByClOrdId(fixture.sent, "SELL-1");
    for (const FIX::Message* report : {&buy, &sell}) {
        assert(report->getField(FIX::FIELD::ExecType) == "F");
        assert(report->getField(FIX::FIELD::OrdStatus) == "2");
        assertNear(number(*report, FIX::FIELD::CumQty), 5);
        assertNear(number(*report, FIX::FIELD::LeavesQty), 0);
        assertNear(number(*report, FIX::FIELD::LastQty), 5);
        assertNear(number(*report, FIX::FIELD::LastPx), 100.25);
        assertNear(number(*report, FIX::FIELD::AvgPx), 100.25);
    }
    assert(buy.getField(FIX::FIELD::OrderID) == "2");
    assert(sell.getField(FIX::FIELD::OrderID) == "1");
}

void testPartialFillQuantitiesAndPrices() {
    Fixture fixture;
    fixture.gateway.onMessage(
        makeOrder("SELL-10", Side::Sell, 99.75, 10),
        fixture.firstSession
    );
    fixture.processCommandAndReceipt();
    fixture.sent.clear();

    fixture.gateway.onMessage(
        makeOrder("BUY-4", Side::Buy, 100.00, 4),
        fixture.secondSession
    );
    fixture.processCommandAndReceipt();

    const FIX::Message& sell = findByClOrdId(fixture.sent, "SELL-10");
    const FIX::Message& buy = findByClOrdId(fixture.sent, "BUY-4");
    assert(sell.getField(FIX::FIELD::OrdStatus) == "1");
    assertNear(number(sell, FIX::FIELD::OrderQty), 10);
    assertNear(number(sell, FIX::FIELD::CumQty), 4);
    assertNear(number(sell, FIX::FIELD::LeavesQty), 6);
    assertNear(number(sell, FIX::FIELD::LastQty), 4);
    assertNear(number(sell, FIX::FIELD::LastPx), 99.75);
    assertNear(number(sell, FIX::FIELD::AvgPx), 99.75);
    assert(buy.getField(FIX::FIELD::OrdStatus) == "2");
    assertNear(number(buy, FIX::FIELD::CumQty), 4);
    assertNear(number(buy, FIX::FIELD::LeavesQty), 0);
}

void testDuplicateClOrdIdIsRejectedBeforeEngine() {
    Fixture fixture;
    FIX44::NewOrderSingle order = makeOrder(
        "DUPLICATE",
        Side::Buy,
        100,
        5
    );
    fixture.gateway.onMessage(order, fixture.firstSession);
    fixture.processCommandAndReceipt();
    fixture.sent.clear();

    fixture.gateway.onMessage(order, fixture.firstSession);
    assert(fixture.commandQueue.empty());
    assert(fixture.sent.size() == 1);
    const FIX::Message& rejection = fixture.sent[0].message;
    assert(rejection.getHeader().getField(FIX::FIELD::MsgType) == "8");
    assert(rejection.getField(FIX::FIELD::ClOrdID) == "DUPLICATE");
    assert(rejection.getField(FIX::FIELD::ExecType) == "8");
    assert(rejection.getField(FIX::FIELD::OrdStatus) == "8");
    assertNear(number(rejection, FIX::FIELD::LeavesQty), 0);
}

void testValidAndUnknownCancellation() {
    Fixture fixture;
    fixture.gateway.onMessage(
        makeOrder("ORIGINAL", Side::Buy, 100, 5),
        fixture.firstSession
    );
    fixture.processCommandAndReceipt();
    fixture.sent.clear();

    fixture.gateway.onMessage(
        makeCancel("CANCEL-1", "ORIGINAL"),
        fixture.firstSession
    );
    assert(!fixture.commandQueue.empty());
    fixture.processCommandAndReceipt();
    assert(fixture.sent.size() == 1);
    const FIX::Message& canceled = fixture.sent[0].message;
    assert(canceled.getField(FIX::FIELD::ClOrdID) == "CANCEL-1");
    assert(canceled.getField(FIX::FIELD::OrigClOrdID) == "ORIGINAL");
    assert(canceled.getField(FIX::FIELD::OrderID) == "1");
    assert(canceled.getField(FIX::FIELD::ExecType) == "4");
    assert(canceled.getField(FIX::FIELD::OrdStatus) == "4");
    assertNear(number(canceled, FIX::FIELD::CumQty), 0);
    assertNear(number(canceled, FIX::FIELD::LeavesQty), 0);

    fixture.sent.clear();
    fixture.gateway.onMessage(
        makeCancel("CANCEL-UNKNOWN", "UNKNOWN"),
        fixture.firstSession
    );
    assert(fixture.commandQueue.empty());
    assert(fixture.sent.size() == 1);
    const FIX::Message& reject = fixture.sent[0].message;
    assert(reject.getHeader().getField(FIX::FIELD::MsgType) == "9");
    assert(reject.getField(FIX::FIELD::ClOrdID) == "CANCEL-UNKNOWN");
    assert(reject.getField(FIX::FIELD::OrigClOrdID) == "UNKNOWN");
    assert(reject.getField(FIX::FIELD::OrderID) == "0");
    assert(reject.getField(FIX::FIELD::CxlRejReason) == "1");
}

void testSessionCannotCancelAnotherSessionsOrder() {
    Fixture fixture;
    fixture.gateway.onMessage(
        makeOrder("OWNED", Side::Buy, 100, 5),
        fixture.firstSession
    );
    fixture.processCommandAndReceipt();
    fixture.sent.clear();

    fixture.gateway.onMessage(
        makeCancel("CROSS-CANCEL", "OWNED"),
        fixture.secondSession
    );
    assert(fixture.commandQueue.empty());
    assert(fixture.sent.size() == 1);
    assert(fixture.sent[0].sessionId == fixture.secondSession);
    assert(fixture.sent[0].message.getHeader().getField(
        FIX::FIELD::MsgType
    ) == "9");
    assert(fixture.sent[0].message.getField(
        FIX::FIELD::CxlRejReason
    ) == "1");
}

void testUnsupportedBusinessFieldsAreRejected() {
    Fixture fixture;
    std::vector<FIX44::NewOrderSingle> invalid;
    invalid.push_back(makeOrder("BAD-SYMBOL", Side::Buy, 100, 5,
                                FIX::OrdType_LIMIT,
                                FIX::TimeInForce_GOOD_TILL_CANCEL,
                                "OTHER"));
    FIX44::NewOrderSingle badSide = makeOrder(
        "BAD-SIDE",
        Side::Buy,
        100,
        5
    );
    badSide.set(FIX::Side(FIX::Side_SELL_SHORT));
    invalid.push_back(badSide);
    invalid.push_back(makeOrder("BAD-TYPE", Side::Buy, 100, 5,
                                FIX::OrdType_STOP));
    invalid.push_back(makeOrder("BAD-TIF", Side::Buy, 100, 5,
                                FIX::OrdType_LIMIT,
                                FIX::TimeInForce_DAY));

    for (const FIX44::NewOrderSingle& message : invalid) {
        fixture.gateway.onMessage(message, fixture.firstSession);
        assert(fixture.commandQueue.empty());
        assert(!fixture.sent.empty());
        const FIX::Message& reject = fixture.sent.back().message;
        assert(reject.getHeader().getField(FIX::FIELD::MsgType) == "j");
        assert(reject.getField(FIX::FIELD::RefMsgType) == "D");
        assert(reject.isSetField(FIX::FIELD::Text));
    }
    assert(fixture.sent.size() == invalid.size());
}

void testQueueFullPreservesRejectedCorrelation() {
    Fixture fixture;
    for (std::size_t index = 0; index < 1023; ++index) {
        assert(fixture.commandQueue.push(InboundCommand{
            999,
            Command{CancelCommand{
                static_cast<RequestId>(10000 + index),
                static_cast<ClientOrderId>(index + 1),
                999
            }}
        }));
    }

    fixture.gateway.onMessage(
        makeOrder("QUEUE-FULL", Side::Buy, 100, 5),
        fixture.firstSession
    );
    assert(fixture.sent.size() == 1);
    const FIX::Message& rejection = fixture.sent[0].message;
    assert(rejection.getField(FIX::FIELD::ClOrdID) == "QUEUE-FULL");
    assert(rejection.getField(FIX::FIELD::ExecType) == "8");
    auto order = fixture.registry.orderContext(1001, "QUEUE-FULL");
    assert(order.has_value());
    assert(!order->active);
    auto request = fixture.registry.requestContext(1);
    assert(request.has_value());
    assert(!request->enginePending);
}

void testLogoutBlocksRequestsUntilLogon() {
    Fixture fixture;
    fixture.gateway.onLogout(fixture.firstSession);
    fixture.gateway.onMessage(
        makeOrder("LOGGED-OUT", Side::Buy, 100, 5),
        fixture.firstSession
    );
    assert(fixture.commandQueue.empty());
    assert(fixture.sent.size() == 1);
    assert(fixture.sent[0].message.getHeader().getField(
        FIX::FIELD::MsgType
    ) == "j");
    assert(fixture.sent[0].message.getField(
        FIX::FIELD::BusinessRejectReason
    ) == "6");

    fixture.gateway.onLogon(fixture.firstSession);
    fixture.gateway.onMessage(
        makeOrder("LOGGED-IN", Side::Buy, 100, 5),
        fixture.firstSession
    );
    assert(!fixture.commandQueue.empty());
}

void testMarketRemainderIsCanceledAfterTrades() {
    Fixture fixture;
    fixture.gateway.onMessage(
        makeOrder("SELL-RESTING", Side::Sell, 100, 2),
        fixture.firstSession
    );
    fixture.processCommandAndReceipt();
    fixture.sent.clear();

    fixture.gateway.onMessage(
        makeOrder(
            "MARKET-BUY",
            Side::Buy,
            0,
            5,
            FIX::OrdType_MARKET,
            FIX::TimeInForce_IMMEDIATE_OR_CANCEL
        ),
        fixture.secondSession
    );
    fixture.processCommandAndReceipt();

    std::size_t marketReports = 0;
    bool sawTrade = false;
    bool sawCanceled = false;
    for (const SentMessage& sent : fixture.sent) {
        if (sent.message.isSetField(FIX::FIELD::ClOrdID) &&
            sent.message.getField(FIX::FIELD::ClOrdID) == "MARKET-BUY") {
            ++marketReports;
            sawTrade |= sent.message.getField(FIX::FIELD::ExecType) == "F";
            sawCanceled |= sent.message.getField(FIX::FIELD::ExecType) == "4";
            if (sent.message.getField(FIX::FIELD::ExecType) == "4") {
                assertNear(number(sent.message, FIX::FIELD::CumQty), 2);
                assertNear(number(sent.message, FIX::FIELD::LeavesQty), 0);
                assertNear(number(sent.message, FIX::FIELD::AvgPx), 100);
            }
        }
    }
    assert(marketReports == 2);
    assert(sawTrade);
    assert(sawCanceled);
}
}

int main() {
    testNewOrderTraversesGatewayAndController();
    testCrossingOrdersProduceBothFillReports();
    testPartialFillQuantitiesAndPrices();
    testDuplicateClOrdIdIsRejectedBeforeEngine();
    testValidAndUnknownCancellation();
    testSessionCannotCancelAnotherSessionsOrder();
    testUnsupportedBusinessFieldsAreRejected();
    testQueueFullPreservesRejectedCorrelation();
    testLogoutBlocksRequestsUntilLogon();
    testMarketRemainderIsCanceledAfterTrades();

    std::cout << "All FIX gateway tests passed.\n";
}
