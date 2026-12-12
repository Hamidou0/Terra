#pragma once

namespace terra::core {
struct Character;
}
namespace terra::config {
struct BalanceConfig;
}

namespace terra::systems {

// Hidden body-speed factor derived from Dexterity, Strength, and Constitution.
// Values below 1.0 are faster; 1.0 is the average-human baseline. Used for
// travel time and work-based task completion.
double bodySpeedFactor(const core::Character& character,
                       const config::BalanceConfig& balance);

} // namespace terra::systems
