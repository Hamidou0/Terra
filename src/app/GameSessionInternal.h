#pragma once

#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::app {

std::string defaultSavePath();
std::string formatDurationMinutes(int minutes);
std::string realmIdForTier(const registry::GameDataRegistry& data, int tier);

} // namespace terra::app
