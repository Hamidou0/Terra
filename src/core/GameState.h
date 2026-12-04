#pragma once

#include "core/Activity.h"
#include "core/Character.h"
#include "core/WorldSimulation.h"

namespace terra::core {

struct GameState {
    bool hasCharacter{false};
    // Master Mode games keep their origination flag so sandbox controls remain
    // available in-game and across save/load.
    bool masterMode{false};
    std::string worldTemplateId{"frontier"};
    // Whole-hour clock progress inside the current world day. Training and
    // other timed activities advance this accumulator and roll over into
    // advanceDay when it reaches 24 hours.
    double hoursIntoDay{0.0};
    ActivityState activity;
    Character character;
    WorldSimulation world;
};

} // namespace terra::core
