#include "Match.hpp"
#include "Order.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

Order makeOrder(
    OrderId id,
    Side side,
    Price price,
    Quantity quantity,
    OrderType type = OrderType::Limit,
    TimeInForce timeInForce = TimeInForce::GTC
) {
    Order order{};

    order.id = id;
    order.clientOrderId = id;
    order.clientId = 1;
    order.price = price;
    order.remainingQuantity = quantity;
    order.side = side;
    order.type = type;
    order.timeInForce = timeInForce;
    order.originalQuantity = quantity;

    return order;
}

bool approximatelyEqual(double left, double right) {
    return std::abs(left - right) < 0.000001;
}

void testNoMatchRests() {
    OrderBook book;

    OrderResult sellResult =
        book.submitOrder(makeOrder(1, Side::Sell, 105, 10));

    OrderResult buyResult =
        book.submitOrder(makeOrder(2, Side::Buy, 104, 10));

    assert(sellResult.trades.empty());
    assert(buyResult.trades.empty());

    assert(book.cancelOrder(1));
    assert(book.cancelOrder(2));
}

void testExactMatch() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Sell, 100, 10));

    OrderResult result =
        book.submitOrder(makeOrder(2, Side::Buy, 100, 10));

    assert(result.trades.size() == 1);

    assert(result.trades[0].buyOrderId == 2);
    assert(result.trades[0].sellOrderId == 1);
    assert(result.trades[0].price == 100);
    assert(result.trades[0].quantity == 10);

    assert(result.executedQuantity == 10);
    assert(result.executedNotional == 1000);
    assert(approximatelyEqual(result.averagePrice(), 100.0));

    assert(!book.cancelOrder(1));
    assert(!book.cancelOrder(2));
}

void testPartialRestingOrderFill() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Sell, 100, 10));

    OrderResult firstResult =
        book.submitOrder(makeOrder(2, Side::Buy, 100, 4));

    assert(firstResult.trades.size() == 1);
    assert(firstResult.trades[0].buyOrderId == 2);
    assert(firstResult.trades[0].sellOrderId == 1);
    assert(firstResult.trades[0].quantity == 4);

    // Six units remain on sell order 1.
    OrderResult secondResult =
        book.submitOrder(makeOrder(3, Side::Buy, 100, 6));

    assert(secondResult.trades.size() == 1);
    assert(secondResult.trades[0].buyOrderId == 3);
    assert(secondResult.trades[0].sellOrderId == 1);
    assert(secondResult.trades[0].quantity == 6);

    assert(!book.cancelOrder(1));
}

void testIncomingRemainderRests() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Sell, 100, 4));

    OrderResult result =
        book.submitOrder(makeOrder(2, Side::Buy, 100, 10));

    assert(result.trades.size() == 1);
    assert(result.trades[0].buyOrderId == 2);
    assert(result.trades[0].sellOrderId == 1);
    assert(result.trades[0].quantity == 4);

    // Six units of buy order 2 should now be resting.
    OrderResult secondResult =
        book.submitOrder(makeOrder(3, Side::Sell, 100, 6));

    assert(secondResult.trades.size() == 1);
    assert(secondResult.trades[0].buyOrderId == 2);
    assert(secondResult.trades[0].sellOrderId == 3);
    assert(secondResult.trades[0].quantity == 6);

    assert(!book.cancelOrder(2));
    assert(!book.cancelOrder(3));
}

void testFifoPriority() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Sell, 100, 5));
    book.submitOrder(makeOrder(2, Side::Sell, 100, 5));

    OrderResult result =
        book.submitOrder(makeOrder(3, Side::Buy, 100, 8));

    assert(result.trades.size() == 2);

    // Sell order 1 arrived first.
    assert(result.trades[0].buyOrderId == 3);
    assert(result.trades[0].sellOrderId == 1);
    assert(result.trades[0].quantity == 5);

    assert(result.trades[1].buyOrderId == 3);
    assert(result.trades[1].sellOrderId == 2);
    assert(result.trades[1].quantity == 3);

    // Two units remain on sell order 2.
    assert(book.cancelOrder(2));
}

void testMultiplePriceLevelsAndAveragePrice() {
    OrderBook book;

    // Insert the worse ask first to verify price priority.
    book.submitOrder(makeOrder(1, Side::Sell, 101, 8));
    book.submitOrder(makeOrder(2, Side::Sell, 100, 2));

    OrderResult result =
        book.submitOrder(makeOrder(3, Side::Buy, 101, 10));

    assert(result.trades.size() == 2);

    assert(result.trades[0].buyOrderId == 3);
    assert(result.trades[0].sellOrderId == 2);
    assert(result.trades[0].price == 100);
    assert(result.trades[0].quantity == 2);

    assert(result.trades[1].buyOrderId == 3);
    assert(result.trades[1].sellOrderId == 1);
    assert(result.trades[1].price == 101);
    assert(result.trades[1].quantity == 8);

    assert(result.executedQuantity == 10);
    assert(result.executedNotional == 1008);
    assert(approximatelyEqual(result.averagePrice(), 100.8));
}

void testSellOrderMatchesHighestBidFirst() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Buy, 99, 3));
    book.submitOrder(makeOrder(2, Side::Buy, 100, 2));

    OrderResult result =
        book.submitOrder(makeOrder(3, Side::Sell, 99, 5));

    assert(result.trades.size() == 2);

    assert(result.trades[0].buyOrderId == 2);
    assert(result.trades[0].sellOrderId == 3);
    assert(result.trades[0].price == 100);
    assert(result.trades[0].quantity == 2);

    assert(result.trades[1].buyOrderId == 1);
    assert(result.trades[1].sellOrderId == 3);
    assert(result.trades[1].price == 99);
    assert(result.trades[1].quantity == 3);
}

void testLimitOrderStopsAtInvalidPrice() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Sell, 100, 2));
    book.submitOrder(makeOrder(2, Side::Sell, 101, 2));

    OrderResult result =
        book.submitOrder(makeOrder(3, Side::Buy, 100, 4));

    assert(result.trades.size() == 1);
    assert(result.trades[0].buyOrderId == 3);
    assert(result.trades[0].sellOrderId == 1);
    assert(result.trades[0].price == 100);
    assert(result.trades[0].quantity == 2);

    // Ask 2 was too expensive and should remain.
    assert(book.cancelOrder(2));

    // Two units of buy order 3 should also remain.
    assert(book.cancelOrder(3));
}

void testMarketRemainderDoesNotRest() {
    OrderBook book;

    book.submitOrder(makeOrder(1, Side::Sell, 100, 2));

    OrderResult result = book.submitOrder(
        makeOrder(
            2,
            Side::Buy,
            0,
            5,
            OrderType::Market,
            TimeInForce::IOC
        )
    );

    assert(result.trades.size() == 1);
    assert(result.trades[0].buyOrderId == 2);
    assert(result.trades[0].sellOrderId == 1);
    assert(result.trades[0].quantity == 2);

    assert(result.executedQuantity == 2);

    // The remaining three units must not enter the book.
    assert(!book.cancelOrder(2));
}

int main() {
    testNoMatchRests();
    testExactMatch();
    testPartialRestingOrderFill();
    testIncomingRemainderRests();
    testFifoPriority();
    testMultiplePriceLevelsAndAveragePrice();
    testSellOrderMatchesHighestBidFirst();
    testLimitOrderStopsAtInvalidPrice();
    testMarketRemainderDoesNotRest();

    std::cout << "All order-book tests passed.\n";
}
