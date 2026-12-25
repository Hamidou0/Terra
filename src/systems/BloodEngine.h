#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

#include <string>
#include <unordered_map>

namespace terra::systems {

struct BloodTickOutcome {
    double damage{0.0};
    double bleedDamage{0.0};
    double toxinDamage{0.0};
    double bloodPercent{1.0};
    bool lethal{false};
    std::string cause; // "blood loss" | "toxin" when lethal
};

// Blood/toxin simulation (plan §5/§6): localized bleed + typed toxin loads on
// a character/combatant, Constitution-scaled damage, clotting/clearance and
// blood recovery per tick (10 game minutes out of combat, one round in
// combat), global blood debuff factors, treatment, and combatant sync.
class BloodEngine {
public:
    BloodEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance)
        : data_(data), balance_(balance) {}

    // --- Character ---
    double bloodPercent(const core::Character& character) const;
    double bloodFactor(const core::Character& character) const;
    // Adds the blood pool node at full when an anatomied character lacks it.
    void ensureBloodNode(core::Character& character) const;
    // tickFraction 1.0 = one full tick (10 minutes / one combat round).
    BloodTickOutcome tickCharacter(core::Character& character, double tickFraction) const;
    void applyBleed(core::Character& character, const std::string& nodeId, double amount) const;
    void applyToxin(core::Character& character, const std::string& nodeId,
                    const std::string& toxinType, double amount) const;
    // Type-specific treatment: reduces matching loads across all parts with
    // the multi-type diminished formula. Returns total load removed. Never
    // restores blood health directly.
    double cureToxins(core::Character& character,
                      const std::unordered_map<std::string, double>& cures) const;
    void restoreBlood(core::Character& character, double percent, double flat) const;
    double partConstitution(const core::Character& character, const std::string& nodeId) const;
    double heartConstitution(const core::Character& character) const;

    // --- Combatant (live bout state) ---
    double combatantBloodPercent(const core::Combatant& combatant) const;
    double combatantBloodFactor(const core::Combatant& combatant) const;
    // live factor relative to the factor baked in at combatant creation, so
    // mid-bout blood loss tightens without double-applying the start debuff.
    double combatantBloodDelta(const core::Combatant& combatant) const;
    BloodTickOutcome tickCombatant(core::Combatant& combatant) const;
    void applyBleed(core::Combatant& combatant, const std::string& nodeId, double amount) const;
    void applyToxin(core::Combatant& combatant, const std::string& nodeId,
                    const std::string& toxinType, double amount) const;
    double cureToxins(core::Combatant& combatant,
                      const std::unordered_map<std::string, double>& cures) const;
    void syncToCharacter(const core::Combatant& combatant, core::Character& character) const;
    void syncFromCharacter(const core::Character& character, core::Combatant& combatant) const;
    double partConstitution(const core::Combatant& combatant, const std::string& nodeId) const;
    double heartConstitution(const core::Combatant& combatant) const;

    double constitutionDamageFactor(double partConstitution, double heartConstitutionValue) const;

    // Harvesting yield (plan §9.5): blood units from a corpse at the given
    // remaining fraction, scaled by proficiency (0 = no skill, no harvest).
    double harvestAmount(double victimBloodPercent, double proficiency) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
