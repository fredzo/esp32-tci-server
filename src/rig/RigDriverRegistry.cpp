#include "rig/RigDriverRegistry.hpp"

namespace ets {

RegistryResult RigDriverRegistry::add(const RigDriverDescriptor& descriptor) {
    if (descriptor.model == RigModel::Unknown || descriptor.name == nullptr ||
        descriptor.factory == nullptr) {
        return RegistryResult::InvalidDescriptor;
    }
    if (find(descriptor.model) != nullptr) {
        return RegistryResult::DuplicateModel;
    }
    if (count_ >= kCapacity) {
        return RegistryResult::Full;
    }
    entries_[count_++] = descriptor;
    return RegistryResult::Ok;
}

const RigDriverDescriptor* RigDriverRegistry::find(RigModel model) const {
    for (size_t i = 0; i < count_; ++i) {
        if (entries_[i].model == model) {
            return &entries_[i];
        }
    }
    return nullptr;
}

const RigDriverDescriptor* RigDriverRegistry::at(size_t index) const {
    return index < count_ ? &entries_[index] : nullptr;
}

std::unique_ptr<IRigDriver> RigDriverRegistry::create(RigModel model,
                                                      IUsbSerialTransport& transport) const {
    const RigDriverDescriptor* descriptor = find(model);
    if (descriptor == nullptr) {
        return nullptr;
    }
    return descriptor->factory(transport);
}

}  // namespace ets
