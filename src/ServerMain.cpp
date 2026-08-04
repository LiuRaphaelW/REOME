#include "MatchingEngineController.hpp"
#include "TcpServer.hpp"
#include "TextGateway.hpp"

#include <atomic>
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#include <utility>

int main(int argc, char* argv[]) {
    std::uint16_t port = 9000;

    if (argc >= 2) {
        port = static_cast<std::uint16_t>(std::stoi(argv[1]));
    }

    MatchingEngineController::CommandQueue commandQueue;
    MatchingEngineController::ReceiptQueue receiptQueue;

    MatchingEngineController controller(commandQueue, receiptQueue);
    TextGateway gateway;
    TcpServer server(port);

    std::atomic<bool> running{true};

    std::thread engineThread([&]() {
        while (running.load(std::memory_order_relaxed)) {
            if (!controller.processOneCommand()) {
                std::this_thread::yield();
            }
        }
    });

    try {
        server.run(
            [&](ClientSessionId sessionId, const std::string& line)
                -> std::optional<std::string> {
                std::optional<Command> command = gateway.parseCommand(line);

                if (!command.has_value()) {
                    return std::string{"REJECTED malformed command"};
                }

                InboundCommand inbound{
                    sessionId,
                    std::move(*command)
                };

                if (!commandQueue.push(std::move(inbound))) {
                    return std::string{"REJECTED command queue full"};
                }

                return std::nullopt;
            },

            [&](const TcpServer::SendToClient& sendToClient) {
                OutboundReceipt outbound{};

                while (receiptQueue.pop(outbound)) {
                    sendToClient(
                        outbound.sessionId,
                        gateway.encodeReceipt(outbound.receipt)
                    );
                }
            }
        );
    } catch (...) {
        running.store(false, std::memory_order_relaxed);
        engineThread.join();
        throw;
    }

    running.store(false, std::memory_order_relaxed);
    engineThread.join();

    return 0;
}