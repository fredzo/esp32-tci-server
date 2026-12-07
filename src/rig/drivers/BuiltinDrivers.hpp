#pragma once

#include "rig/RigDriverRegistry.hpp"

namespace ets {

// Single place that knows concrete drivers. Adding a radio = one new line here.
bool registerBuiltinDrivers(RigDriverRegistry& registry);

}  // namespace ets
