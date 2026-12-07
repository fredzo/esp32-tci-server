#include "tci/TciParser.hpp"

#include <cctype>
#include <limits>

namespace ets {

namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string_view trim(std::string_view text) {
    while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
    return text;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

struct ModulationName {
    RigMode mode;
    const char* name;
};

constexpr ModulationName kModulations[] = {
    {RigMode::AM, "am"},     {RigMode::LSB, "lsb"},   {RigMode::USB, "usb"},   {RigMode::CW, "cw"},
    {RigMode::FM, "nfm"},    {RigMode::DATA_L, "digl"}, {RigMode::DATA_U, "digu"},
};

}  // namespace

bool parseTciCommand(std::string_view text, TciCommand& out) {
    out = TciCommand{};
    text = trim(text);
    const size_t colon = text.find(':');
    const std::string_view name = trim(text.substr(0, colon));
    if (name.empty() || name.size() > TciCommand::kMaxNameLength) {
        return false;
    }
    for (size_t i = 0; i < name.size(); ++i) {
        out.name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    }

    if (colon == std::string_view::npos) {
        return true;
    }
    std::string_view rest = text.substr(colon + 1);
    while (true) {
        const size_t comma = rest.find(',');
        const std::string_view arg = trim(rest.substr(0, comma));
        if (!arg.empty()) {
            if (out.argCount >= TciCommand::kMaxArgs) {
                return false;
            }
            out.args[out.argCount++] = arg;
        }
        if (comma == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(comma + 1);
    }
    return true;
}

bool parseTciUnsigned(std::string_view text, uint64_t& out) {
    if (text.empty() || text.size() > 19) {
        return false;
    }
    uint64_t value = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return false;
        }
        value = value * 10U + static_cast<uint64_t>(c - '0');
    }
    out = value;
    return true;
}

bool parseTciBool(std::string_view text) {
    return equalsIgnoreCase(text, "true") || text == "1";
}

const char* toTciModulation(RigMode mode) {
    for (const ModulationName& entry : kModulations) {
        if (entry.mode == mode) return entry.name;
    }
    return nullptr;
}

RigMode fromTciModulation(std::string_view name) {
    for (const ModulationName& entry : kModulations) {
        if (equalsIgnoreCase(name, entry.name)) return entry.mode;
    }
    return RigMode::Unknown;
}

}  // namespace ets
