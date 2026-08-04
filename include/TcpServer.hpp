#pragma once

#include "Message.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

class TcpServer {
public:
    using LineHandler =
        std::function<std::optional<std::string>(ClientSessionId, const std::string&)>;

    using SendToClient =
        std::function<bool(ClientSessionId, const std::string&)>;

    using TickHandler =
        std::function<void(const SendToClient&)>;

    explicit TcpServer(std::uint16_t port);

    void run(
        const LineHandler& handleLine,
        const TickHandler& handleTick
    );

private:
    std::uint16_t port_;
};