#include "FixMessageConverter.hpp"

#include <Fields.h>
#include <FixValues.h>

#include <cmath>
#include <stdexcept>
#include <utility>
#include <limits>

namespace {
constexpr Quantity MaxExactlyRepresentableInteger = 1ULL << 53;

Side decodeSide(const FIX::Side& side) {
    if (side == FIX::Side_BUY) {
        return Side::Buy;
    }
    if (side == FIX::Side_SELL) {
        return Side::Sell;
    }
    throw FIX::IncorrectTagValue(side.getTag());
}
}

FixMessageConverter::FixMessageConverter(FixMessageConverterConfig config)
    : config_(std::move(config)) {
    if (config_.symbol.empty()) {
        throw std::invalid_argument("FIX symbol must not be empty");
    }
    if (config_.priceScale <= 0 ||
        static_cast<std::uint64_t>(config_.priceScale) >
            MaxExactlyRepresentableInteger) {
        throw std::invalid_argument(
            "FIX price scale must be positive and safely representable"
        );
    }
}

DecodedFixNewOrder FixMessageConverter::decode(
    const FIX44::NewOrderSingle& message
) const {
    FIX::ClOrdID clOrdId;
    FIX::Symbol symbol;
    FIX::Side fixSide;
    FIX::OrderQty fixQuantity;
    FIX::OrdType fixOrderType;
    FIX::TimeInForce fixTimeInForce;

    message.get(clOrdId);
    message.get(symbol);
    message.get(fixSide);
    message.get(fixQuantity);
    message.get(fixOrderType);
    message.get(fixTimeInForce);

    if (clOrdId.getValue().empty()) {
        throw FIX::IncorrectTagValue(clOrdId.getTag());
    }
    if (symbol.getValue() != config_.symbol) {
        throw FIX::IncorrectTagValue(symbol.getTag());
    }

    const double quantity = fixQuantity.getValue();
    if (!std::isfinite(quantity) || quantity <= 0.0 ||
        std::floor(quantity) != quantity ||
        quantity > static_cast<long double>(MaxExactlyRepresentableInteger)) {
        throw FIX::IncorrectTagValue(fixQuantity.getTag());
    }

    OrderType orderType;
    Price price{0};
    if (fixOrderType == FIX::OrdType_LIMIT) {
        FIX::Price fixPrice;
        message.get(fixPrice);
        orderType = OrderType::Limit;
        price = toEnginePrice(fixPrice.getValue());
    } else if (fixOrderType == FIX::OrdType_MARKET) {
        orderType = OrderType::Market;
    } else {
        throw FIX::IncorrectTagValue(fixOrderType.getTag());
    }

    TimeInForce timeInForce;
    if (fixTimeInForce == FIX::TimeInForce_GOOD_TILL_CANCEL) {
        timeInForce = TimeInForce::GTC;
    } else if (fixTimeInForce == FIX::TimeInForce_IMMEDIATE_OR_CANCEL) {
        timeInForce = TimeInForce::IOC;
    } else {
        throw FIX::IncorrectTagValue(fixTimeInForce.getTag());
    }
    if (orderType == OrderType::Market && timeInForce != TimeInForce::IOC) {
        throw FIX::IncorrectTagValue(fixTimeInForce.getTag());
    }

    return DecodedFixNewOrder{
        clOrdId.getValue(),
        symbol.getValue(),
        decodeSide(fixSide),
        price,
        static_cast<Quantity>(quantity),
        orderType,
        timeInForce
    };
}

DecodedFixCancel FixMessageConverter::decode(
    const FIX44::OrderCancelRequest& message
) const {
    FIX::ClOrdID clOrdId;
    FIX::OrigClOrdID origClOrdId;
    FIX::Symbol symbol;
    FIX::Side fixSide;

    message.get(clOrdId);
    message.get(origClOrdId);
    message.get(symbol);
    message.get(fixSide);

    if (clOrdId.getValue().empty()) {
        throw FIX::IncorrectTagValue(clOrdId.getTag());
    }
    if (origClOrdId.getValue().empty()) {
        throw FIX::IncorrectTagValue(origClOrdId.getTag());
    }
    if (symbol.getValue() != config_.symbol) {
        throw FIX::IncorrectTagValue(symbol.getTag());
    }

    return DecodedFixCancel{
        clOrdId.getValue(),
        origClOrdId.getValue(),
        symbol.getValue(),
        decodeSide(fixSide)
    };
}

Price FixMessageConverter::toEnginePrice(double price) const {
    if (!std::isfinite(price) || price <= 0.0) {
        throw FIX::IncorrectTagValue(FIX::FIELD::Price);
    }

    const double scaledPrice = price * static_cast<double>(config_.priceScale);
    const double roundedPrice = std::round(scaledPrice);
    if (!std::isfinite(scaledPrice) ||
        std::abs(scaledPrice - roundedPrice) > 0.000001 ||
        static_cast<long double>(roundedPrice) >
            static_cast<long double>(std::numeric_limits<Price>::max())) {
        throw FIX::IncorrectTagValue(FIX::FIELD::Price);
    }
    return static_cast<Price>(roundedPrice);
}
