#include "TextGateway.hpp"

#include <sstream>
#include <string>


namespace{
    std::optional<Side> parseSide(const std::string& value) {
        if (value == "BUY") {
            return Side::Buy;
        }

        if(value == "SELL") {
            return Side::Sell;
        }

        return std::nullopt;
    }

    std::optional<OrderType> parseOrderType(const std::string& value) {
        if (value == "LIMIT") {
            return OrderType::Limit;
        }

        if (value == "MARKET") {
            return OrderType::Market;
        }

        return std::nullopt;
    }

    std::optional<TimeInForce> parseTimeInForce(const std::string& value) {
        if (value == "GTC") {
            return TimeInForce::GTC;
        }

        if (value == "IOC") {
            return TimeInForce::IOC;
        }

        return std::nullopt;
    }
}


std::optional<SubmitOrderCommand> TextGateway::parseSubmitCommand(const std::string& line) const {
    std::istringstream input(line);

    std::string commandType;
    RequestId requestId{};
    ClientId clientId{};
    ClientOrderId clientOrderId{};
    std::string sideText;
    Price price{};
    Quantity quantity{};
    std::string orderTypeText;
    std::string timeInForceText;

    input >> commandType
          >> requestId
          >> clientId
          >> clientOrderId
          >> sideText
          >> price
          >> quantity
          >> orderTypeText
          >> timeInForceText;

    if (!input || commandType !="SUBMIT") {
    return std::nullopt;
    }

    std::string extra;
    if (input >> extra) {
        return std::nullopt;
    }

    std::optional<Side> side = parseSide(sideText);
    std::optional<OrderType> orderType = parseOrderType(orderTypeText);
    std::optional<TimeInForce> timeInForce = parseTimeInForce(timeInForceText);

    if (!side || !orderType || !timeInForce || !quantity) {
        return std::nullopt;
    }

    Order order{};
    order.id = 0;
    order.clientOrderId = clientOrderId;
    order.clientId = clientId;
    order.price = price;
    order.originalQuantity = quantity;
    order.remainingQuantity = quantity;
    order.side = *side;
    order.type = *orderType;
    order.timeInForce = *timeInForce;

    return SubmitOrderCommand{
        requestId,
        order
    };
}


std::optional<CancelCommand> TextGateway::parseCancelCommand(const std::string& line) const {
    std::istringstream input(line);

    std::string commandType;
    RequestId requestId{};
    ClientId clientId{};
    ClientOrderId clientOrderId{};

    input >> commandType >> requestId >> clientId >> clientOrderId;

    if (!input || commandType != "CANCEL") {
        return std::nullopt;
    }

    std::string extra;
    if (input >> extra) {
        return std::nullopt;
    }

    return CancelCommand{
        requestId,
        clientOrderId,
        clientId
    };
}

std::optional<Command> TextGateway::parseCommand(const std::string& line) const {
    std::istringstream input(line);

    std::string commandType;
    input >> commandType;

    if (commandType == "SUBMIT") {
        return parseSubmitCommand(line);
    }
    
    if (commandType == "CANCEL") {
        return parseCancelCommand(line);
    }

    return std::nullopt;
}

std::string TextGateway::encodeReceipt(const Receipt& receipt) const {
    std::ostringstream output;

    switch (receipt.type) {
    case ReceiptType::Accepted:
        output << "ACCEPTED "
               << receipt.requestId << ' '
               << receipt.clientId << ' '
               << receipt.clientOrderId << ' '
               << "EXECUTED "
               << receipt.orderResult.executedQuantity << ' '
               << "TRADES "
               << receipt.orderResult.trades.size();
        
        for (const Trade& trade : receipt.orderResult.trades) {
            output << " ["
                   << trade.buyOrderId << ' '
                   << trade.sellOrderId << ' '
                   << trade.price << ' '
                   << trade.quantity
                   << ']';
        }
        break;
    
    case ReceiptType::Canceled:
        output << "CANCELLED "
               << receipt.requestId << ' '
               << receipt.clientId << ' '
               << receipt.clientOrderId;
        break;
    
    case ReceiptType::Rejected:
        output << "REJECTED "
               << receipt.requestId << ' '
               << receipt.clientId << ' '
               << receipt.clientOrderId;
        break;

    case ReceiptType::Trade:
        output << "TRADE "
               << receipt.requestId << ' '
               << receipt.clientId << ' '
               << receipt.clientOrderId;
        break;
    }

    return output.str();
}
