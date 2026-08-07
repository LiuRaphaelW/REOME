#include "TextGateway.hpp"

#include <cassert>
#include <iostream>
#include <optional>
#include <variant>

void testValidSubmitParses() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 BUY 50 10 LIMIT GTC"
    );

    assert(command.has_value());
    assert(std::holds_alternative<SubmitOrderCommand>(*command));

    const SubmitOrderCommand& submit =
        std::get<SubmitOrderCommand>(*command);

    assert(submit.requestId == 1);
    assert(submit.order.clientId == 42);
    assert(submit.order.id == 0);
    assert(submit.order.clientOrderId == 100);
    assert(submit.order.side == Side::Buy);
    assert(submit.order.price == 50);
    assert(submit.order.originalQuantity == 10);
    assert(submit.order.remainingQuantity == 10);
    assert(submit.order.type == OrderType::Limit);
    assert(submit.order.timeInForce == TimeInForce::GTC);
}

void testValidSellSubmitParses() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 2 43 101 SELL 55 20 MARKET IOC"
    );

    assert(command.has_value());
    assert(std::holds_alternative<SubmitOrderCommand>(*command));

    const SubmitOrderCommand& submit =
        std::get<SubmitOrderCommand>(*command);

    assert(submit.requestId == 2);
    assert(submit.order.clientId == 43);
    assert(submit.order.id == 0);
    assert(submit.order.clientOrderId == 101);
    assert(submit.order.side == Side::Sell);
    assert(submit.order.price == 55);
    assert(submit.order.originalQuantity == 20);
    assert(submit.order.remainingQuantity == 20);
    assert(submit.order.type == OrderType::Market);
    assert(submit.order.timeInForce == TimeInForce::IOC);
}

void testValidCancelParses() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "CANCEL 3 42 100"
    );

    assert(command.has_value());
    assert(std::holds_alternative<CancelCommand>(*command));

    const CancelCommand& cancel =
        std::get<CancelCommand>(*command);

    assert(cancel.requestId == 3);
    assert(cancel.clientId == 42);
    assert(cancel.clientOrderId == 100);
}

void testBadCommandTypeRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "AMEND 1 42 100 BUY 50 10 LIMIT GTC"
    );

    assert(!command.has_value());
}

void testBadSideRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 HOLD 50 10 LIMIT GTC"
    );

    assert(!command.has_value());
}

void testBadOrderTypeRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 BUY 50 10 STOP GTC"
    );

    assert(!command.has_value());
}

void testBadTimeInForceRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 BUY 50 10 LIMIT DAY"
    );

    assert(!command.has_value());
}

void testMissingSubmitFieldRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 BUY 50 10 LIMIT"
    );

    assert(!command.has_value());
}

void testExtraSubmitFieldRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 BUY 50 10 LIMIT GTC EXTRA"
    );

    assert(!command.has_value());
}

void testZeroQuantityRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "SUBMIT 1 42 100 BUY 50 0 LIMIT GTC"
    );

    assert(!command.has_value());
}

void testMissingCancelFieldRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "CANCEL 1 42"
    );

    assert(!command.has_value());
}

void testExtraCancelFieldRejected() {
    TextGateway gateway;

    std::optional<Command> command = gateway.parseCommand(
        "CANCEL 1 42 100 EXTRA"
    );

    assert(!command.has_value());
}

void testAcceptedReceiptEncodesClientOrderIdAndExecutions() {
    TextGateway gateway;
    Receipt receipt{
        ReceiptType::Accepted,
        7,
        42,
        9001,
        100,
        OrderResult{
            {Trade{1, 9001, 9000, 50, 3}},
            3,
            150
        }
    };

    assert(gateway.encodeReceipt(receipt) ==
        "ACCEPTED 7 42 100 EXECUTED 3 TRADES 1 [9001 9000 50 3]");
}

int main() {
    testValidSubmitParses();
    testValidSellSubmitParses();
    testValidCancelParses();
    testBadCommandTypeRejected();
    testBadSideRejected();
    testBadOrderTypeRejected();
    testBadTimeInForceRejected();
    testMissingSubmitFieldRejected();
    testExtraSubmitFieldRejected();
    testZeroQuantityRejected();
    testMissingCancelFieldRejected();
    testExtraCancelFieldRejected();
    testAcceptedReceiptEncodesClientOrderIdAndExecutions();

    std::cout << "All text gateway tests passed.\n";
}
