#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <cstdint>

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    std::uint16_t port = 9000;

    if (argc >= 2) {
        host = argv[1];
    }

    if (argc >= 3) {
        port = std::stoi(argv[2]);
    }

    int socketFd = socket(AF_INET, SOCK_STREAM, 0);

    if (socketFd < 0) {
        throw std::runtime_error("Failed to create socket");
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));

    if (inet_pton(AF_INET, host.c_str(), &address.sin_addr) <= 0) {
        close(socketFd);
        throw std::runtime_error("Invalid address");
    }

    if (connect(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        close(socketFd);
        throw std::runtime_error("Failed to connect");
    }
    
    std::cout << "Connected. Type commands:\n";

    std::string line;

    while (std::getline(std::cin, line)) {
        line.push_back('\n');

        send(socketFd, line.data(), line.size(), 0);

        char buffer[1024];
        ssize_t bytesRead = recv(socketFd, buffer, sizeof(buffer) - 1, 0);

        if (bytesRead <= 0) {
            break;
        }

        buffer[bytesRead] = '\0';
        std::cout << buffer;
    }
    close(socketFd);
    return 0;
}