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
    SpscQueue<Command, 1024> commandQueue;
    SpscQueue<Receipt, 1024> receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(!controller.processOneCommand());
}

void testSubmitCommandProducesAcceptedReceipt() {
    SpscQueue<Command, 1024> commandQueue;
    SpscQueue<Receipt, 1024> receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    SubmitOrderCommand command{
        1,
        makeOrder(100, 42, Side::Sell, 100, 10),
        42
    };

    assert(commandQueue.push(command));
    assert(controller.processOneCommand());

    Receipt receipt{};

    assert(receiptQueue.pop(receipt));
    assert(receipt.type == ReceiptType::Accepted);
    assert(receipt.requestId == 1);
    assert(receipt.clientId == 42);
    assert(receipt.orderId == 100);
    assert(receipt.orderResult.trades.empty());
}

void testSubmitCommandProducesTradeReceipt() {
    SpscQueue<Command, 1024> commandQueue;
    SpscQueue<Receipt, 1024> receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(SubmitOrderCommand{
        1,
        makeOrder(100, 42, Side::Sell, 100, 10),
        42
    }));

    assert(controller.processOneCommand());

    Receipt ignored{};
    assert(receiptQueue.pop(ignored));

    assert(commandQueue.push(SubmitOrderCommand{
        2,
        makeOrder(101, 43, Side::Buy, 100, 10),
        43
    }));

    assert(controller.processOneCommand());

    Receipt receipt{};
    assert(receiptQueue.pop(receipt));

    assert(receipt.type == ReceiptType::Accepted);
    assert(receipt.requestId == 2);
    assert(receipt.clientId == 43);
    assert(receipt.orderId == 101);
    assert(receipt.orderResult.trades.size() == 1);
    assert(receipt.orderResult.trades[0].buyOrderId == 101);
    assert(receipt.orderResult.trades[0].sellOrderId == 100);
    assert(receipt.orderResult.trades[0].price == 100);
    assert(receipt.orderResult.trades[0].quantity == 10);
}

void testCancelCommandProducesCanceledReceipt() {
    SpscQueue<Command, 1024> commandQueue;
    SpscQueue<Receipt, 1024> receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(SubmitOrderCommand{
        1,
        makeOrder(100, 42, Side::Sell, 100, 10),
        42
    }));

    assert(controller.processOneCommand());

    Receipt ignored{};
    assert(receiptQueue.pop(ignored));

    assert(commandQueue.push(CancelCommand{
        2,
        100,
        42
    }));

    assert(controller.processOneCommand());

    Receipt receipt{};
    assert(receiptQueue.pop(receipt));

    assert(receipt.type == ReceiptType::Canceled);
    assert(receipt.requestId == 2);
    assert(receipt.clientId == 42);
    assert(receipt.orderId == 100);
}

void testCancelUnknownOrderProducesRejectedReceipt() {
    SpscQueue<Command, 1024> commandQueue;
    SpscQueue<Receipt, 1024> receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(CancelCommand{
        1,
        999,
        42
    }));

    assert(controller.processOneCommand());

    Receipt receipt{};
    assert(receiptQueue.pop(receipt));

    assert(receipt.type == ReceiptType::Rejected);
    assert(receipt.requestId == 1);
    assert(receipt.clientId == 42);
    assert(receipt.orderId == 999);
}

int main() {
    testControllerReturnsFalseWhenNoCommand();
    testSubmitCommandProducesAcceptedReceipt();
    testSubmitCommandProducesTradeReceipt();
    testCancelCommandProducesCanceledReceipt();
    testCancelUnknownOrderProducesRejectedReceipt();

    std::cout << "All controller tests passed.\n";
}