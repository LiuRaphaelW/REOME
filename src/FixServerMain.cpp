#include "FixGateway.hpp"
#include "FixSessionRegistry.hpp"
#include "MatchingEngineController.hpp"

#include <Log.h>
#include <MessageStore.h>
#include <SessionSettings.h>
#include <SocketAcceptor.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>

namespace {
std::atomic<bool> running{true};

void stopServer(int) {
    running.store(false, std::memory_order_relaxed);
}
}

int main(int argc, char* argv[]) {
    const std::string configuration = argc > 1
        ? argv[1]
        : "config/fix_acceptor.cfg";

    std::signal(SIGINT, stopServer);
    std::signal(SIGTERM, stopServer);

    try {
        FIX::SessionSettings settings(configuration);
        MatchingEngineController::CommandQueue commandQueue;
        MatchingEngineController::ReceiptQueue receiptQueue;
        MatchingEngineController controller(commandQueue, receiptQueue);
        FixSessionRegistry registry;

        for (const FIX::SessionID& sessionId : settings.getSessions()) {
            const FIX::Dictionary& sessionSettings = settings.get(sessionId);
            registry.registerSession(
                sessionId,
                static_cast<ClientSessionId>(
                    sessionSettings.getInt("ClientSessionId")
                ),
                static_cast<ClientId>(sessionSettings.getInt("ClientId"))
            );
        }

        FixGateway gateway(commandQueue, receiptQueue, registry);
        FIX::MemoryStoreFactory storeFactory;
        FIX::ScreenLogFactory logFactory(settings);
        FIX::SocketAcceptor acceptor(
            gateway,
            storeFactory,
            settings,
            logFactory
        );

        std::atomic<bool> controllerRunning{true};
        std::thread controllerThread([&] {
            while (running.load(std::memory_order_relaxed) ||
                   !commandQueue.empty()) {
                if (!controller.processOneCommand()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
            controllerRunning.store(false, std::memory_order_release);
        });

        try {
            acceptor.start();
            std::cout << "FIX acceptor listening; press Ctrl-C to stop.\n";
            while (running.load(std::memory_order_relaxed)) {
                bool processed = false;
                while (gateway.processOneReceipt()) {
                    processed = true;
                }
                if (!processed) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
            acceptor.stop();
            while (controllerRunning.load(std::memory_order_acquire) ||
                   !receiptQueue.empty()) {
                if (!gateway.processOneReceipt()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        } catch (...) {
            running.store(false, std::memory_order_relaxed);
            acceptor.stop();
            while (controllerRunning.load(std::memory_order_acquire) ||
                   !receiptQueue.empty()) {
                if (!gateway.processOneReceipt()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
            controllerThread.join();
            throw;
        }

        controllerThread.join();
        std::cout << "FIX acceptor stopped.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FIX server error: " << error.what() << '\n';
        return 1;
    }
}
