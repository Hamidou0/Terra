#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

struct EncounterUnitInput {
    core::Character character;
    bool boss{false};
    bool elite{false};
    std::string archetype; // bandit, guard, sect, beast, common
    // The actual generated signature item this actor carries. It drops only if
    // the actor is defeated.
    std::string signatureItemId;
};

struct BossPhaseDefinition {
    std::string name;
    int healthPercentThreshold{50};
    double damageMultiplier{1.25};
    double defenseMultiplier{1.15};
    // Optional adds introduced when this phase triggers.
    std::vector<EncounterUnitInput> reinforcements;
};

struct EncounterSetup {
    // sparring, guard, bandit, sect, beast
    std::string archetype{"bandit"};
    std::string terrain;
    std::string weather;
    // Explicit encounter-level environment modifier (1.0 = neutral).
    double terrainModifier{1.0};
    // none, phalanx, wedge, circle, skirmish
    std::string playerFormation{"none"};
    std::string enemyFormation{"none"};
    std::vector<core::Character> playerAllies;
    std::vector<EncounterUnitInput> enemies;
    std::vector<BossPhaseDefinition> bossPhases;
    bool lethal{true};
    std::uint64_t seed{0x51A7E11Cull};
};

struct EncounterUnitResult {
    std::string name;
    bool ally{false};
    bool boss{false};
    bool survived{true};
    bool fled{false};
    bool surrendered{false};
    std::string signatureItemId;
};

struct EncounterOutcome {
    bool playerWon{false};
    bool playerFled{false};
    bool playerDied{false};
    bool nonLethalYield{false};
    int rounds{0};
    int enemiesDefeated{0};
    int enemiesFled{0};
    int enemiesSurrendered{0};
    int playerAlliesLost{0};
    double totalPlayerDamage{0.0};
    double terrainModifier{1.0};
    std::vector<std::string> signatureDrops;
    std::vector<EncounterUnitResult> units;
    std::vector<std::string> log;
};

// Multi-unit encounter layer above the existing 1v1 CombatEngine. It reuses
// real derived combatants, armor/anatomy resolution, deterministic RNG,
// formation roles, boss phase triggers, and archetype morale/surrender rules.
// The 1v1 formulas themselves remain untouched.
class EncounterEngine {
public:
    EncounterEngine(const registry::GameDataRegistry& data,
                    const registry::ItemRegistry& items,
                    const config::BalanceConfig& balance);

    EncounterOutcome resolve(core::Character& player, const EncounterSetup& setup) const;

    static double formationDamageMultiplier(const std::string& formation);
    static bool formationGuardsBackline(const std::string& formation);
    static double defaultTerrainModifier(const std::string& terrain,
                                         const std::string& weather);

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
