#pragma once

#include <string>

struct ClientSession {
    int socketFd{-1};
    std::string pendingInput;
};