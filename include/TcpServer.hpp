#pragma once

#include <cstdint>
#include <functional>
#include <string>

class TcpServer {
public:
    explicit TcpServer(std::uint16_t port);

    void run(const std::function<std::string(const std::string&)>& handleLine);

private:
    std::uint16_t port_;
};