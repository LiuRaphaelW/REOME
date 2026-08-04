#include "MatchingEngineController.hpp"

#include <cassert>
#include <iostream>

Order makeOrder(
    OrderId id,
    ClientId clientId,
    Side side,
    Price price,
    Quantity quantity,
    OrderType type = OrderType::Limit,
    TimeInForce timeInForce = TimeInForce::GTC
) {
    return Order{
        id,
        clientId,
        price,
        type,
        quantity,
        quantity,
        side,
        timeInForce
    };
}

void testControllerReturnsFalseWhenNoCommand() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(!controller.processOneCommand());
}

void testSubmitCommandProducesAcceptedReceipt() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(InboundCommand{
        7,
        Command{SubmitOrderCommand{
            1,
            makeOrder(100, 42, Side::Sell, 100, 10)
        }}
    }));

    assert(controller.processOneCommand());

    OutboundReceipt outbound{};

    assert(receiptQueue.pop(outbound));
    assert(outbound.sessionId == 7);
    assert(outbound.receipt.type == ReceiptType::Accepted);
    assert(outbound.receipt.requestId == 1);
    assert(outbound.receipt.clientId == 42);
    assert(outbound.receipt.orderId == 100);
    assert(outbound.receipt.orderResult.trades.empty());
}

void testSubmitCommandProducesTradeReceipt() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(InboundCommand{
        7,
        Command{SubmitOrderCommand{
            1,
            makeOrder(100, 42, Side::Sell, 100, 10)
        }}
    }));

    assert(controller.processOneCommand());

    OutboundReceipt ignored{};
    assert(receiptQueue.pop(ignored));
    assert(ignored.sessionId == 7);

    assert(commandQueue.push(InboundCommand{
        8,
        Command{SubmitOrderCommand{
            2,
            makeOrder(101, 43, Side::Buy, 100, 10)
        }}
    }));

    assert(controller.processOneCommand());

    OutboundReceipt outbound{};
    assert(receiptQueue.pop(outbound));

    assert(outbound.sessionId == 8);
    assert(outbound.receipt.type == ReceiptType::Accepted);
    assert(outbound.receipt.requestId == 2);
    assert(outbound.receipt.clientId == 43);
    assert(outbound.receipt.orderId == 101);
    assert(outbound.receipt.orderResult.trades.size() == 1);
    assert(outbound.receipt.orderResult.trades[0].buyOrderId == 101);
    assert(outbound.receipt.orderResult.trades[0].sellOrderId == 100);
    assert(outbound.receipt.orderResult.trades[0].price == 100);
    assert(outbound.receipt.orderResult.trades[0].quantity == 10);
}

void testCancelCommandProducesCanceledReceipt() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(InboundCommand{
        7,
        Command{SubmitOrderCommand{
            1,
            makeOrder(100, 42, Side::Sell, 100, 10)
        }}
    }));

    assert(controller.processOneCommand());

    OutboundReceipt ignored{};
    assert(receiptQueue.pop(ignored));

    assert(commandQueue.push(InboundCommand{
        7,
        Command{CancelCommand{
            2,
            100,
            42
        }}
    }));

    assert(controller.processOneCommand());

    OutboundReceipt outbound{};
    assert(receiptQueue.pop(outbound));

    assert(outbound.sessionId == 7);
    assert(outbound.receipt.type == ReceiptType::Canceled);
    assert(outbound.receipt.requestId == 2);
    assert(outbound.receipt.clientId == 42);
    assert(outbound.receipt.orderId == 100);
}

void testCancelUnknownOrderProducesRejectedReceipt() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(InboundCommand{
        9,
        Command{CancelCommand{
            1,
            999,
            42
        }}
    }));

    assert(controller.processOneCommand());

    OutboundReceipt outbound{};
    assert(receiptQueue.pop(outbound));

    assert(outbound.sessionId == 9);
    assert(outbound.receipt.type == ReceiptType::Rejected);
    assert(outbound.receipt.requestId == 1);
    assert(outbound.receipt.clientId == 42);
    assert(outbound.receipt.orderId == 999);
}

int main() {
    testControllerReturnsFalseWhenNoCommand();
    testSubmitCommandProducesAcceptedReceipt();
    testSubmitCommandProducesTradeReceipt();
    testCancelCommandProducesCanceledReceipt();
    testCancelUnknownOrderProducesRejectedReceipt();

    std::cout << "All controller tests passed.\n";
}