#pragma once

#include "core/Character.h"
#include "registry/GameDataRegistry.h"

namespace terra::ui {

class CharacterCreationScreen {
public:
    bool draw(const registry::GameDataRegistry& data, core::Character& character);
};

} // namespace terra::ui
