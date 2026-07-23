#include "MatchingEngineController.hpp"
#include "TcpServer.hpp"
#include "TextGateway.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <utility>

namespace {
    std::string makeResponse(const Receipt& receipt) {
        if (receipt.type == ReceiptType::Accepted) {
            return "ACCEPTED requestId=" + std::to_string(receipt.requestId) +
                   " orderId=" + std::to_string(receipt.orderId) +
                   " trades=" + std::to_string(receipt.orderResult.trades.size());
        }

        if (receipt.type == ReceiptType::Canceled) {
            return "CANCELED requestId=" + std::to_string(receipt.requestId) +
                   " orderId=" + std::to_string(receipt.orderId);
        }

        if (receipt.type == ReceiptType::Rejected) {
            return "REJECTED requestId=" + std::to_string(receipt.requestId) +
                   " orderId=" + std::to_string(receipt.orderId);
        }

        return "EVENT";
    }
}

int main(int argc, char* argv[]) {
    std::uint16_t port = 9000;

    if (argc >= 2) {
        port = static_cast<std::uint16_t>(std::stoi(argv[1]));
    }

    SpscQueue<Command, 1024> commandQueue;
    SpscQueue<Receipt, 1024> receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);
    TextGateway gateway;
    TcpServer server(port);

    server.run([&](const std::string& line) {
        std::optional<Command> command = gateway.parseCommand(line);

        if (!command.has_value()) {
            return std::string{"REJECTED malformed command"};
        }

        if (!commandQueue.push(std::move(*command))) {
            return std::string{"REJECTED command queue full"};
        }

        if (!controller.processOneCommand()) {
            return std::string{"REJECTED controller failed"};
        }

        Receipt receipt{};

        if (!receiptQueue.pop(receipt)) {
            return std::string{"REJECTED no receipt produced"};
        }

        return makeResponse(receipt);
    });

    return 0;
}