#pragma once

#include "core/Character.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

class CharacterGenerator {
public:
    explicit CharacterGenerator(const registry::GameDataRegistry& data) : data_(data) {}
    core::Character generate(const std::string& raceId, const std::string& subraceId,
                             const std::string& backgroundId, int rerollsRemaining = 3) const;

private:
    const registry::GameDataRegistry& data_;
};

} // namespace terra::systems
