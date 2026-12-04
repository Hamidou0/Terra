#pragma once

#include "core/Character.h"
#include "core/WorldSimulation.h"

namespace terra::core {

struct GameState {
    bool hasCharacter{false};
    std::string worldTemplateId{"frontier"};
    Character character;
    WorldSimulation world;
};

} // namespace terra::core
