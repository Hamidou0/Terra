#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

struct CombatStyleGain {
    bool success{false};
    bool leveled{false};
    bool atTrainerCap{false};
    int previousLevel{0};
    int level{0};
    double experienceGained{0.0};
    std::vector<std::string> unlockedTechniques;
    std::string message;
};

// Owns combat-style progression, trainer caps, style bonuses, and unlock
// gating. Style growth is stored on the Character, so the engine is stateless.
class CombatStyleEngine {
public:
    CombatStyleEngine(const registry::GameDataRegistry& data,
                      const registry::ItemRegistry& items,
                      const config::BalanceConfig& balance);

    const registry::CombatStyleDefinition* style(const std::string& styleId) const;
    int levelFor(const core::Character& character, const std::string& styleId) const;
    double experienceFor(const core::Character& character, const std::string& styleId) const;
    const registry::CombatStyleLevelDefinition* levelEntry(
        const registry::CombatStyleDefinition& style, int level) const;
    double experienceToNextLevel(const core::Character& character,
                                 const registry::CombatStyleDefinition& style) const;

    CombatStyleGain train(core::Character& character, const std::string& styleId,
                          double hours, int trainerCap);
    CombatStyleGain awardSparring(core::Character& character, const std::string& styleId,
                                  double experience, int trainerCap);

    // Combat style after considering the technique and the equipped main-hand
    // weapon. Generic techniques inherit the weapon style; unarmed characters
    // fall back to bare_fist when available.
    std::string styleForTechnique(const core::Character& character,
                                  const registry::TechniqueDefinition& technique) const;
    core::CombatSkill apply(const core::Character& character,
                            const registry::TechniqueDefinition& technique,
                            core::CombatSkill skill) const;

    bool canLearnTechnique(const core::Character& character,
                           const registry::TechniqueDefinition& technique,
                           std::string& reason) const;
    std::vector<std::string> unlockedTechniques(const registry::CombatStyleDefinition& style,
                                                int level) const;

private:
    const core::ItemDefinition* equippedMainHand(const core::Character& character) const;
    core::CombatStyleState& ensureState(core::Character& character,
                                        const std::string& styleId) const;
    int levelForExperience(const registry::CombatStyleDefinition& style, double experience) const;
    CombatStyleGain applyExperience(core::Character& character,
                                    const registry::CombatStyleDefinition& style,
                                    double experience, int trainerCap);

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
