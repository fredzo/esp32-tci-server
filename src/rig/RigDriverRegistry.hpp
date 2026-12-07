#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "rig/IRigDriver.hpp"
#include "usb/IUsbSerialTransport.hpp"

namespace ets {

using RigDriverFactory = std::unique_ptr<IRigDriver> (*)(IUsbSerialTransport& transport);

struct RigDriverDescriptor {
    RigModel model = RigModel::Unknown;
    const char* name = nullptr;
    RigDriverFactory factory = nullptr;
};

enum class RegistryResult : uint8_t {
    Ok,
    InvalidDescriptor,
    DuplicateModel,
    Full,
};

// Populated once at startup, read-only afterwards.
class RigDriverRegistry {
public:
    static constexpr size_t kCapacity = 8;

    RegistryResult add(const RigDriverDescriptor& descriptor);
    const RigDriverDescriptor* find(RigModel model) const;
    const RigDriverDescriptor* at(size_t index) const;
    size_t size() const { return count_; }
    std::unique_ptr<IRigDriver> create(RigModel model, IUsbSerialTransport& transport) const;

private:
    std::array<RigDriverDescriptor, kCapacity> entries_{};
    size_t count_ = 0;
};

}  // namespace ets
