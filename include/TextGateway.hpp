#pragma once

#include "Message.hpp"

#include <optional>
#include <string>

class TextGateway {
public:
    std::optional<Command> parseCommand(const std::string& line) const;
    std::string encodeReceipt(const Receipt& receipt) const;
private:
    std::optional<SubmitOrderCommand> parseSubmitCommand(const std::string& line) const;
    std::optional<CancelCommand> parseCancelCommand(const std::string& line) const;
};