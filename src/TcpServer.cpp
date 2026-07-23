#include "TcpServer.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace{
    void sendAll(int socketFd, const std::string& message) {
        const char* data = message.data();
        std::size_t remaining = message.size();

        while(remaining > 0) {
            ssize_t sent = send(socketFd, data, remaining, 0);
            
            if (sent <= 0) {
                return;
            }

            data += sent;
            remaining -= static_cast<std::size_t>(sent);
        }
    }

    void handleClient(int clientFd, const std::function<std::string(const std::string&)>& handleLine) {
        std::string pending;
        char buffer[1024];

        while (true) {
            ssize_t bytesRead = recv(clientFd, buffer, sizeof(buffer), 0);

            if (bytesRead <= 0) {
                break;
            }

            pending.append(buffer, static_cast<std::size_t>(bytesRead));

            std::size_t newlinePosition = pending.find('\n');

            while (newlinePosition != std::string::npos) {
                std::string line = pending.substr(0, newlinePosition);

                if(!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }

                pending.erase(0, newlinePosition + 1);

                std::string response = handleLine(line);
                response.push_back('\n');

                sendAll(clientFd, response);

                newlinePosition = pending.find('\n');
            }
        }
        close(clientFd);
    }
}

TcpServer::TcpServer(std::uint16_t port) : port_(port) {}

void TcpServer::run(const std::function<std::string(const std::string&)>& handleLine) {
    int serverFd = socket(AF_INET, SOCK_STREAM, 0);

    if (serverFd < 0) {
        throw std::runtime_error("failed to create socket");
    }

    int reuse = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port_);

    if (bind(serverFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        close(serverFd);
        throw std::runtime_error("Failed to bind socket");
    }

    if (listen(serverFd, 8) < 0) {
        close(serverFd);
        throw std::runtime_error("Failed to listen");
    }

    std::cout<< "Server lustening on port " << port_ << '\n';

    while (true) {
        int clientFd = accept(serverFd, nullptr, nullptr);

        if (clientFd < 0) {
            std::cerr << "Failed to accept client\n";
            continue;
        }

        std::cout << "Client connected\n";
        handleClient(clientFd, handleLine);
        std::cout << "Client disconnected\n";
    }
}