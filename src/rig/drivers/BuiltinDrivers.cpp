#include "rig/drivers/BuiltinDrivers.hpp"

#include "rig/drivers/Icom7300Driver.hpp"
#include "rig/drivers/WolfDriver.hpp"
#include "rig/drivers/YaesuFt991Driver.hpp"

namespace ets {

bool registerBuiltinDrivers(RigDriverRegistry& registry) {
    bool ok = registry.add(Icom7300Driver::descriptor()) == RegistryResult::Ok;
    ok = (registry.add(YaesuFt991Driver::descriptor()) == RegistryResult::Ok) && ok;
    ok = (registry.add(WolfDriver::descriptor()) == RegistryResult::Ok) && ok;
    return ok;
}

}  // namespace ets
