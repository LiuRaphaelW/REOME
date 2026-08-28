#pragma once

#include "FixMessageConverter.hpp"
#include "FixReceiptEncoder.hpp"
#include "FixSessionRegistry.hpp"
#include "MatchingEngineController.hpp"

#include <Application.h>
#include <MessageCracker.h>
#include <Session.h>
#include <fix44/NewOrderSingle.h>
#include <fix44/OrderCancelRequest.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <string>

class FixGateway : public FIX::Application,
                   public FIX::MessageCracker {
public:
    using FIX44::MessageCracker::onMessage;

    using Sender = std::function<bool(FIX::Message&, const FIX::SessionID&)>;

    FixGateway(
        MatchingEngineController::CommandQueue& commandQueue,
        MatchingEngineController::ReceiptQueue& receiptQueue,
        FixSessionRegistry& registry,
        FixMessageConverter converter = FixMessageConverter{},
        FixReceiptEncoder encoder = FixReceiptEncoder{},
        Sender sender = {}
    );

    void onCreate(const FIX::SessionID& sessionId) override;
    void onLogon(const FIX::SessionID& sessionId) override;
    void onLogout(const FIX::SessionID& sessionId) override;
    void toAdmin(FIX::Message& message, const FIX::SessionID& sessionId) override;
    void toApp(FIX::Message& message, const FIX::SessionID& sessionId)
        EXCEPT(FIX::DoNotSend) override;
    void fromAdmin(
        const FIX::Message& message,
        const FIX::SessionID& sessionId
    ) EXCEPT(
        FIX::FieldNotFound,
        FIX::IncorrectDataFormat,
        FIX::IncorrectTagValue,
        FIX::RejectLogon
    ) override;
    void fromApp(
        const FIX::Message& message,
        const FIX::SessionID& sessionId
    ) EXCEPT(
        FIX::FieldNotFound,
        FIX::IncorrectDataFormat,
        FIX::IncorrectTagValue,
        FIX::UnsupportedMessageType
    ) override;

    void onMessage(
        const FIX44::NewOrderSingle& message,
        const FIX::SessionID& sessionId
    ) override;
    void onMessage(
        FIX44::NewOrderSingle& message,
        const FIX::SessionID& sessionId
    ) override;
    void onMessage(
        const FIX44::OrderCancelRequest& message,
        const FIX::SessionID& sessionId
    ) override;
    void onMessage(
        FIX44::OrderCancelRequest& message,
        const FIX::SessionID& sessionId
    ) override;

    bool processOneReceipt();

private:
    void handleSubmitReceipt(
        const Receipt& receipt,
        const FixRequestContext& request
    );
    void handleCancelReceipt(
        const Receipt& receipt,
        const FixRequestContext& request
    );
    void emitTrade(OrderId orderId, Quantity quantity, Price price);
    void sendExecutionReport(
        const FixOrderContext& order,
        const std::string& clOrdId,
        FixOrderStatus status,
        std::optional<Quantity> lastQuantity = std::nullopt,
        std::optional<Price> lastPrice = std::nullopt,
        const std::string& text = "",
        const std::string& origClOrdId = ""
    );
    void sendNewOrderRejection(
        const FIX::SessionID& sessionId,
        const DecodedFixNewOrder& decoded,
        const std::string& text
    );
    void sendCancelReject(
        const FIX::SessionID& sessionId,
        const DecodedFixCancel& decoded,
        FixCancelRejectReason reason,
        const std::string& text
    );
    void sendBusinessReject(
        const FIX::SessionID& sessionId,
        const std::string& refMsgType,
        const std::string& referenceId,
        int reason,
        const std::string& text
    );
    bool send(FIX::Message& message, const FIX::SessionID& sessionId);
    std::string nextExecId();

    MatchingEngineController::CommandQueue& commandQueue_;
    MatchingEngineController::ReceiptQueue& receiptQueue_;
    FixSessionRegistry& registry_;
    FixMessageConverter converter_;
    FixReceiptEncoder encoder_;
    Sender sender_;
    std::atomic<std::uint64_t> nextExecId_{1};
    std::mutex senderMutex_;
};
