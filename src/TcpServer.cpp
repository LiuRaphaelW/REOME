#include "TcpServer.hpp"
#include "ClientSession.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstddef>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
    int createServerSocket(std::uint16_t port) {
        int serverFd = socket(AF_INET, SOCK_STREAM, 0);

        if (serverFd < 0) {
            throw std::runtime_error("Failed to create socket");
        }

        int reuse = 1;

        if (setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
            close(serverFd);
            throw std::runtime_error("Failed to set socket options");
        }

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(port);

        if (bind(serverFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
            close(serverFd);
            throw std::runtime_error("Failed to bind socket");
        }

        if (listen(serverFd, 8) < 0) {
            close(serverFd);
            throw std::runtime_error("Failed to listen");
        }

        return serverFd;
    }

    void sendAll(int socketFd, const std::string& message) {
        const char* data = message.data();
        std::size_t remaining = message.size();

        while (remaining > 0) {
            ssize_t sent = send(socketFd, data, remaining, 0);

            if (sent <= 0) {
                return;
            }

            data += sent;
            remaining -= static_cast<std::size_t>(sent);
        }
    }

    bool readFromClient(
        ClientSession& client,
        const TcpServer::LineHandler& handleLine
    ) {
        char buffer[1024];

        ssize_t bytesRead = recv(client.socketFd, buffer, sizeof(buffer), 0);

        if (bytesRead <= 0) {
            return false;
        }

        client.pendingInput.append(buffer, static_cast<std::size_t>(bytesRead));

        std::size_t newlinePosition = client.pendingInput.find('\n');

        while (newlinePosition != std::string::npos) {
            std::string line = client.pendingInput.substr(0, newlinePosition);

            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            client.pendingInput.erase(0, newlinePosition + 1);

            std::optional<std::string> response = handleLine(client.sessionId, line);

            if (response.has_value()) {
                std::string outgoing = *response;
                outgoing.push_back('\n');
                sendAll(client.socketFd, outgoing);
            }

            newlinePosition = client.pendingInput.find('\n');
        }

        return true;
    }
}

TcpServer::TcpServer(std::uint16_t port)
    : port_(port) {
}

void TcpServer::run(
    const LineHandler& handleLine,
    const TickHandler& handleTick
) {
    int serverFd = createServerSocket(port_);

    std::cout << "Server listening on port " << port_ << '\n';

    std::vector<pollfd> pollFds;
    std::vector<ClientSession> clients;
    ClientSessionId nextSessionId{1};

    pollFds.push_back(pollfd{
        serverFd,
        POLLIN,
        0
    });

    while (true) {
        int readyCount = poll(pollFds.data(), pollFds.size(), 10);

        if (readyCount < 0) {
            throw std::runtime_error("poll failed");
        }

        if ((pollFds[0].revents & POLLIN) != 0) {
            int clientFd = accept(serverFd, nullptr, nullptr);

            if (clientFd >= 0) {
                clients.push_back(ClientSession{
                    nextSessionId++,
                    clientFd,
                    ""
                });

                pollFds.push_back(pollfd{
                    clientFd,
                    POLLIN,
                    0
                });

                std::cout << "Client connected. Total clients: "
                          << clients.size() << '\n';
            }
        }

        for (std::size_t i = 1; i < pollFds.size();) {
            bool shouldRemoveClient = false;

            if ((pollFds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                shouldRemoveClient = true;
            } else if ((pollFds[i].revents & POLLIN) != 0) {
                ClientSession& client = clients[i - 1];

                if (!readFromClient(client, handleLine)) {
                    shouldRemoveClient = true;
                }
            }

            if (shouldRemoveClient) {
                close(pollFds[i].fd);

                clients.erase(clients.begin() + static_cast<long>(i - 1));
                pollFds.erase(pollFds.begin() + static_cast<long>(i));

                std::cout << "Client disconnected. Total clients: "
                          << clients.size() << '\n';
            } else {
                ++i;
            }
        }

        SendToClient sendToClient = [&](ClientSessionId sessionId, const std::string& message) {
            for (ClientSession& client : clients) {
                if (client.sessionId == sessionId) {
                    std::string outgoing = message;
                    outgoing.push_back('\n');
                    sendAll(client.socketFd, outgoing);
                    return true;
                }
            }

            return false;
        };

        handleTick(sendToClient);
    }

    close(serverFd);
}