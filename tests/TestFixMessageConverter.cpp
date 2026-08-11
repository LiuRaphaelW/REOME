#include "FixMessageConverter.hpp"

#include <Fields.h>
#include <FixValues.h>

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
FIX44::NewOrderSingle makeOrder(
    char orderType = FIX::OrdType_LIMIT,
    char timeInForce = FIX::TimeInForce_GOOD_TILL_CANCEL,
    bool includePrice = true
) {
    FIX44::NewOrderSingle message{
        FIX::ClOrdID{"ORDER-1"},
        FIX::Side{FIX::Side_BUY},
        FIX::TransactTime{},
        FIX::OrdType{orderType}
    };
    message.set(FIX::Symbol("REOME"));
    message.set(FIX::OrderQty(7));
    message.set(FIX::TimeInForce(timeInForce));
    if (includePrice) {
        message.set(FIX::Price(100.25));
    }
    return message;
}

template<typename Exception, typename Function>
void assertThrows(Function function) {
    bool rejected = false;
    try {
        function();
    } catch (const Exception&) {
        rejected = true;
    }
    assert(rejected);
}

template<typename Function>
void assertRejected(Function function) {
    assertThrows<FIX::Exception>(function);
}

void testValidLimitGtcOrder() {
    FixMessageConverter converter;
    DecodedFixNewOrder order = converter.decode(makeOrder());

    assert(order.clOrdId == "ORDER-1");
    assert(order.symbol == "REOME");
    assert(order.side == Side::Buy);
    assert(order.price == 10025);
    assert(order.quantity == 7);
    assert(order.orderType == OrderType::Limit);
    assert(order.timeInForce == TimeInForce::GTC);
}

void testValidMarketIocOrder() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder(
        FIX::OrdType_MARKET,
        FIX::TimeInForce_IMMEDIATE_OR_CANCEL,
        false
    );
    message.set(FIX::Side(FIX::Side_SELL));

    DecodedFixNewOrder order = converter.decode(message);
    assert(order.side == Side::Sell);
    assert(order.price == 0);
    assert(order.orderType == OrderType::Market);
    assert(order.timeInForce == TimeInForce::IOC);
}

void testValidCancellationRequest() {
    FixMessageConverter converter;
    FIX44::OrderCancelRequest message{
        FIX::OrigClOrdID{"ORDER-1"},
        FIX::ClOrdID{"CANCEL-1"},
        FIX::Side{FIX::Side_BUY},
        FIX::TransactTime{}
    };
    message.set(FIX::Symbol("REOME"));

    DecodedFixCancel cancel = converter.decode(message);
    assert(cancel.clOrdId == "CANCEL-1");
    assert(cancel.origClOrdId == "ORDER-1");
    assert(cancel.symbol == "REOME");
    assert(cancel.side == Side::Buy);
}

void testUnsupportedSymbol() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder();
    message.set(FIX::Symbol("OTHER"));
    assertRejected([&] { converter.decode(message); });
}

void testUnsupportedSide() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder();
    message.set(FIX::Side(FIX::Side_SELL_SHORT));
    assertRejected([&] { converter.decode(message); });
}

void testUnsupportedOrderType() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder(FIX::OrdType_STOP);
    assertRejected([&] { converter.decode(message); });
}

void testUnsupportedTimeInForce() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder(
        FIX::OrdType_LIMIT,
        FIX::TimeInForce_DAY
    );
    assertRejected([&] { converter.decode(message); });
}

void testMarketOrderWithUnsupportedTimeInForce() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder(
        FIX::OrdType_MARKET,
        FIX::TimeInForce_GOOD_TILL_CANCEL,
        false
    );
    assertRejected([&] { converter.decode(message); });
}

void testMissingLimitPrice() {
    FixMessageConverter converter;
    FIX44::NewOrderSingle message = makeOrder(
        FIX::OrdType_LIMIT,
        FIX::TimeInForce_GOOD_TILL_CANCEL,
        false
    );
    assertRejected([&] { converter.decode(message); });
}

void testInvalidQuantities() {
    FixMessageConverter converter;
    const double invalidQuantities[] = {
        0.0,
        -1.0,
        1.5,
        std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN(),
        1.0e20
    };

    for (double quantity : invalidQuantities) {
        FIX44::NewOrderSingle message = makeOrder();
        message.set(FIX::OrderQty(quantity));
        assertRejected([&] { converter.decode(message); });
    }
}

void testInvalidPrices() {
    FixMessageConverter converter;
    const double invalidPrices[] = {
        0.0,
        -1.0,
        100.001,
        std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN(),
        1.0e17
    };

    for (double price : invalidPrices) {
        FIX44::NewOrderSingle message = makeOrder();
        message.set(FIX::Price(price));
        assertRejected([&] { converter.decode(message); });
    }
}

void testCustomSymbolAndPriceScale() {
    FixMessageConverter converter(FixMessageConverterConfig{"ALT", 1000});
    FIX44::NewOrderSingle message = makeOrder();
    message.set(FIX::Symbol("ALT"));
    message.set(FIX::Price(100.125));

    DecodedFixNewOrder order = converter.decode(message);
    assert(order.symbol == "ALT");
    assert(order.price == 100125);
}

void testInvalidConfiguration() {
    assertThrows<std::invalid_argument>([] {
        FixMessageConverter converter(FixMessageConverterConfig{"", 100});
    });
    assertThrows<std::invalid_argument>([] {
        FixMessageConverter converter(FixMessageConverterConfig{"REOME", 0});
    });
    assertThrows<std::invalid_argument>([] {
        FixMessageConverter converter(FixMessageConverterConfig{"REOME", -1});
    });
}
}

int main() {
    testValidLimitGtcOrder();
    testValidMarketIocOrder();
    testValidCancellationRequest();
    testUnsupportedSymbol();
    testUnsupportedSide();
    testUnsupportedOrderType();
    testUnsupportedTimeInForce();
    testMarketOrderWithUnsupportedTimeInForce();
    testMissingLimitPrice();
    testInvalidQuantities();
    testInvalidPrices();
    testCustomSymbolAndPriceScale();
    testInvalidConfiguration();

    std::cout << "All FIX message converter tests passed.\n";
}
