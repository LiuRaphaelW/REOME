#pragma once

#include "Message.hpp"
#include <string>

struct ClientSession {
    ClientSessionId sessionId{};
    int socketFd{-1};
    std::string pendingInput;
};