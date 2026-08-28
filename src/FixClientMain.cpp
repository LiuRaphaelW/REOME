#include "Order.hpp"

#include <Application.h>
#include <Fields.h>
#include <FixValues.h>
#include <Log.h>
#include <MessageStore.h>
#include <MessageCracker.h>
#include <Session.h>
#include <SessionSettings.h>
#include <SocketInitiator.h>
#include <fix44/ExecutionReport.h>
#include <fix44/NewOrderSingle.h>
#include <fix44/OrderCancelReject.h>
#include <fix44/OrderCancelRequest.h>

#include <chrono>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

class FixDemoClient : public FIX::Application,
                      public FIX::MessageCracker {
public:
    using FIX40::MessageCracker::onMessage;
    using FIX41::MessageCracker::onMessage;
    using FIX42::MessageCracker::onMessage;
    using FIX43::MessageCracker::onMessage;
    using FIX44::MessageCracker::onMessage;
    using FIX50::MessageCracker::onMessage;
    using FIX50SP1::MessageCracker::onMessage;
    using FIX50SP2::MessageCracker::onMessage;
    using FIXT11::MessageCracker::onMessage;

    void onCreate(const FIX::SessionID&) override {
    }

    void onLogon(const FIX::SessionID& sessionId) override {
        {
            std::lock_guard lock(mutex_);
            sessionId_ = sessionId;
            loggedOn_ = true;
        }
        condition_.notify_all();
        std::cout << "Logged on: " << sessionId << '\n';
    }

    void onLogout(const FIX::SessionID& sessionId) override {
        {
            std::lock_guard lock(mutex_);
            loggedOn_ = false;
        }
        condition_.notify_all();
        std::cout << "Logged out: " << sessionId << '\n';
    }

    void toAdmin(FIX::Message&, const FIX::SessionID&) override {
    }

    void toApp(FIX::Message&, const FIX::SessionID&)
        EXCEPT(FIX::DoNotSend) override {
    }

    void fromAdmin(const FIX::Message&, const FIX::SessionID&)
        EXCEPT(
            FIX::FieldNotFound,
            FIX::IncorrectDataFormat,
            FIX::IncorrectTagValue,
            FIX::RejectLogon
        ) override {
    }

    void fromApp(
        const FIX::Message& message,
        const FIX::SessionID& sessionId
    ) EXCEPT(
        FIX::FieldNotFound,
        FIX::IncorrectDataFormat,
        FIX::IncorrectTagValue,
        FIX::UnsupportedMessageType
    ) override {
        FIX::MessageCracker::crack(message, sessionId);
    }

    void onMessage(
        const FIX44::ExecutionReport& report,
        const FIX::SessionID&
    ) override {
        std::cout << "ExecutionReport"
                  << " ClOrdID=" << report.getField(FIX::FIELD::ClOrdID)
                  << " OrderID=" << report.getField(FIX::FIELD::OrderID)
                  << " ExecType=" << report.getField(FIX::FIELD::ExecType)
                  << " OrdStatus=" << report.getField(FIX::FIELD::OrdStatus)
                  << " CumQty=" << report.getField(FIX::FIELD::CumQty)
                  << " LeavesQty=" << report.getField(FIX::FIELD::LeavesQty)
                  << " AvgPx=" << report.getField(FIX::FIELD::AvgPx)
                  << '\n';
    }

    void onMessage(
        const FIX44::OrderCancelReject& reject,
        const FIX::SessionID&
    ) override {
        std::cout << "OrderCancelReject"
                  << " ClOrdID=" << reject.getField(FIX::FIELD::ClOrdID)
                  << " OrigClOrdID="
                  << reject.getField(FIX::FIELD::OrigClOrdID)
                  << " Reason=" << reject.getField(FIX::FIELD::CxlRejReason)
                  << " Text="
                  << (reject.isSetField(FIX::FIELD::Text)
                          ? reject.getField(FIX::FIELD::Text)
                          : "")
                  << '\n';
    }

    bool waitForLogon(std::chrono::seconds timeout) {
        std::unique_lock lock(mutex_);
        return condition_.wait_for(lock, timeout, [&] { return loggedOn_; });
    }

    bool sendLimit(
        const std::string& clOrdId,
        Side side,
        double price,
        double quantity
    ) {
        FIX44::NewOrderSingle order{
            FIX::ClOrdID(clOrdId),
            FIX::Side(side == Side::Buy ? FIX::Side_BUY : FIX::Side_SELL),
            FIX::TransactTime{},
            FIX::OrdType(FIX::OrdType_LIMIT)
        };
        order.set(FIX::Symbol("REOME"));
        order.set(FIX::OrderQty(quantity));
        order.set(FIX::Price(price));
        order.set(FIX::TimeInForce(FIX::TimeInForce_GOOD_TILL_CANCEL));
        return send(order);
    }

    bool sendMarket(
        const std::string& clOrdId,
        Side side,
        double quantity
    ) {
        FIX44::NewOrderSingle order{
            FIX::ClOrdID(clOrdId),
            FIX::Side(side == Side::Buy ? FIX::Side_BUY : FIX::Side_SELL),
            FIX::TransactTime{},
            FIX::OrdType(FIX::OrdType_MARKET)
        };
        order.set(FIX::Symbol("REOME"));
        order.set(FIX::OrderQty(quantity));
        order.set(FIX::TimeInForce(FIX::TimeInForce_IMMEDIATE_OR_CANCEL));
        return send(order);
    }

    bool sendCancel(
        const std::string& clOrdId,
        const std::string& origClOrdId,
        Side side
    ) {
        FIX44::OrderCancelRequest cancel{
            FIX::OrigClOrdID(origClOrdId),
            FIX::ClOrdID(clOrdId),
            FIX::Side(side == Side::Buy ? FIX::Side_BUY : FIX::Side_SELL),
            FIX::TransactTime{}
        };
        cancel.set(FIX::Symbol("REOME"));
        return send(cancel);
    }

private:
    bool send(FIX::Message& message) {
        std::lock_guard lock(mutex_);
        if (!loggedOn_) {
            return false;
        }
        return FIX::Session::sendToTarget(message, sessionId_);
    }

    std::mutex mutex_;
    std::condition_variable condition_;
    FIX::SessionID sessionId_;
    bool loggedOn_{false};
};

namespace {
bool parseSide(const std::string& value, Side& side) {
    if (value == "buy" || value == "BUY") {
        side = Side::Buy;
        return true;
    }
    if (value == "sell" || value == "SELL") {
        side = Side::Sell;
        return true;
    }
    return false;
}

void printUsage() {
    std::cout << "Commands:\n"
              << "  limit <ClOrdID> <buy|sell> <price> <quantity>\n"
              << "  market <ClOrdID> <buy|sell> <quantity>\n"
              << "  cancel <ClOrdID> <OrigClOrdID> <buy|sell>\n"
              << "  quit\n";
}
}

int main(int argc, char* argv[]) {
    const std::string configuration = argc > 1
        ? argv[1]
        : "config/fix_initiator.cfg";

    try {
        FIX::SessionSettings settings(configuration);
        FixDemoClient application;
        FIX::MemoryStoreFactory storeFactory;
        FIX::ScreenLogFactory logFactory(settings);
        FIX::SocketInitiator initiator(
            application,
            storeFactory,
            settings,
            logFactory
        );
        initiator.start();
        if (!application.waitForLogon(std::chrono::seconds(10))) {
            std::cerr << "Timed out waiting for FIX logon.\n";
            initiator.stop();
            return 1;
        }

        printUsage();
        std::string line;
        while (std::cout << "> " && std::getline(std::cin, line)) {
            std::istringstream input(line);
            std::string command;
            input >> command;
            if (command == "quit" || command == "exit") {
                break;
            }

            std::string clOrdId;
            std::string origClOrdId;
            std::string sideText;
            double price = 0;
            double quantity = 0;
            Side side{};
            bool sent = false;
            if (command == "limit" &&
                input >> clOrdId >> sideText >> price >> quantity &&
                parseSide(sideText, side)) {
                sent = application.sendLimit(
                    clOrdId,
                    side,
                    price,
                    quantity
                );
            } else if (command == "market" &&
                       input >> clOrdId >> sideText >> quantity &&
                       parseSide(sideText, side)) {
                sent = application.sendMarket(clOrdId, side, quantity);
            } else if (command == "cancel" &&
                       input >> clOrdId >> origClOrdId >> sideText &&
                       parseSide(sideText, side)) {
                sent = application.sendCancel(
                    clOrdId,
                    origClOrdId,
                    side
                );
            } else {
                printUsage();
                continue;
            }
            std::cout << (sent ? "Sent\n" : "Not sent\n");
        }

        initiator.stop();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FIX client error: " << error.what() << '\n';
        return 1;
    }
}
