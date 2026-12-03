#pragma once

#include "core/Character.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

namespace terra::ui {

class CharacterCreationScreen {
public:
    bool draw(const registry::GameDataRegistry& data, core::Character& character, const registry::ItemRegistry& items);
};

} // namespace terra::ui
