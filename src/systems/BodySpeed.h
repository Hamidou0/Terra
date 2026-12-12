#pragma once

namespace terra::core {
struct Character;
}
namespace terra::config {
struct BalanceConfig;
}
namespace terra::registry {
class GameDataRegistry;
}

namespace terra::systems {

// Hidden body-speed factor derived from Dexterity, Strength, and Constitution.
// Values below 1.0 are faster; 1.0 is the average-human baseline. Used for
// travel time and work-based task completion.
double bodySpeedFactor(const core::Character& character,
                       const config::BalanceConfig& balance);

// Cumulative core-attribute multiplier for the character's current realm.
// This is the game's permanent power curve (3x for standard realms, 10x from
// Body Integration onward), so it doubles as the realm speed multiplier:
// higher realms travel, gather, and farm proportionally faster. Values are
// 1.0 or greater; there is deliberately no hard cap.
double realmSpeedMultiplier(const core::Character& character,
                            const registry::GameDataRegistry& data);

} // namespace terra::systems
