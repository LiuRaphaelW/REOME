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
        0,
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
    assert(outbound.receipt.orderId == 1);
    assert(outbound.receipt.clientOrderId == 100);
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
    assert(outbound.receipt.orderId == 2);
    assert(outbound.receipt.clientOrderId == 101);
    assert(outbound.receipt.orderResult.trades.size() == 1);
    assert(outbound.receipt.orderResult.trades[0].buyOrderId == 2);
    assert(outbound.receipt.orderResult.trades[0].sellOrderId == 1);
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
    assert(outbound.receipt.orderId == 1);
    assert(outbound.receipt.clientOrderId == 100);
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
    assert(outbound.receipt.orderId == 0);
    assert(outbound.receipt.clientOrderId == 999);
}

void testDifferentClientsCanUseSameClientOrderIdAndTrade() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;
    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(InboundCommand{
        1,
        Command{SubmitOrderCommand{
            1,
            makeOrder(100, 10, Side::Sell, 50, 5)
        }}
    }));
    assert(controller.processOneCommand());

    OutboundReceipt sellReceipt{};
    assert(receiptQueue.pop(sellReceipt));
    assert(sellReceipt.receipt.type == ReceiptType::Accepted);
    assert(sellReceipt.receipt.clientOrderId == 100);

    assert(commandQueue.push(InboundCommand{
        2,
        Command{SubmitOrderCommand{
            2,
            makeOrder(100, 20, Side::Buy, 50, 5)
        }}
    }));
    assert(controller.processOneCommand());

    OutboundReceipt buyReceipt{};
    assert(receiptQueue.pop(buyReceipt));
    assert(buyReceipt.receipt.type == ReceiptType::Accepted);
    assert(buyReceipt.receipt.clientOrderId == 100);
    assert(buyReceipt.receipt.orderResult.trades.size() == 1);
    assert(buyReceipt.receipt.orderResult.trades[0].sellOrderId == 1);
    assert(buyReceipt.receipt.orderResult.trades[0].buyOrderId == 2);
}

void testSameClientCannotReuseActiveClientOrderId() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;
    MatchingEngineController controller(commandQueue, receiptQueue);

    for (RequestId requestId : {1, 2}) {
        assert(commandQueue.push(InboundCommand{
            1,
            Command{SubmitOrderCommand{
                requestId,
                makeOrder(100, 10, Side::Buy, 50, 5)
            }}
        }));
        assert(controller.processOneCommand());
    }

    OutboundReceipt first{};
    OutboundReceipt duplicate{};
    assert(receiptQueue.pop(first));
    assert(receiptQueue.pop(duplicate));
    assert(first.receipt.type == ReceiptType::Accepted);
    assert(duplicate.receipt.type == ReceiptType::Rejected);
    assert(duplicate.receipt.clientOrderId == 100);
}

void testWrongClientCannotCancelAnotherClientsOrder() {
    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;
    MatchingEngineController controller(commandQueue, receiptQueue);

    assert(commandQueue.push(InboundCommand{
        1,
        Command{SubmitOrderCommand{
            1,
            makeOrder(100, 10, Side::Sell, 50, 5)
        }}
    }));
    assert(controller.processOneCommand());
    OutboundReceipt ignored{};
    assert(receiptQueue.pop(ignored));

    assert(commandQueue.push(InboundCommand{
        2,
        Command{CancelCommand{2, 100, 20}}
    }));
    assert(controller.processOneCommand());
    OutboundReceipt rejected{};
    assert(receiptQueue.pop(rejected));
    assert(rejected.receipt.type == ReceiptType::Rejected);

    assert(commandQueue.push(InboundCommand{
        1,
        Command{CancelCommand{3, 100, 10}}
    }));
    assert(controller.processOneCommand());
    OutboundReceipt canceled{};
    assert(receiptQueue.pop(canceled));
    assert(canceled.receipt.type == ReceiptType::Canceled);
}

int main() {
    testControllerReturnsFalseWhenNoCommand();
    testSubmitCommandProducesAcceptedReceipt();
    testSubmitCommandProducesTradeReceipt();
    testCancelCommandProducesCanceledReceipt();
    testCancelUnknownOrderProducesRejectedReceipt();
    testDifferentClientsCanUseSameClientOrderIdAndTrade();
    testSameClientCannotReuseActiveClientOrderId();
    testWrongClientCannotCancelAnotherClientsOrder();

    std::cout << "All controller tests passed.\n";
}
