#pragma once

#include "Npc.h"

#include <vector>

namespace terra::core {

struct WorldSimulation {
    long long day{0};
    std::vector<Npc> npcs;
};

} // namespace terra::core
