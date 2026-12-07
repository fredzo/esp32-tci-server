#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "rig/RigTypes.hpp"

namespace ets {

// One TCI command without its ';' terminator (TCI Protocol 2.1, section 3.1).
struct TciCommand {
    static constexpr size_t kMaxNameLength = 31;
    static constexpr size_t kMaxArgs = 8;

    std::array<char, kMaxNameLength + 1> name{};  // lower-case
    std::array<std::string_view, kMaxArgs> args{};
    size_t argCount = 0;

    bool is(const char* expected) const { return std::strcmp(name.data(), expected) == 0; }
};

// Arguments are views into `text`, which must outlive `out`. Empty arguments are discarded.
bool parseTciCommand(std::string_view text, TciCommand& out);

bool parseTciUnsigned(std::string_view text, uint64_t& out);
bool parseTciBool(std::string_view text);

// Only modes whose TCI names appear in the TCI 2.1 specification are mapped.
const char* toTciModulation(RigMode mode);
RigMode fromTciModulation(std::string_view name);

}  // namespace ets
