#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"
#include "systems/CultivationEngine.h"

#include <optional>
#include <string>

namespace terra::systems {

struct TechniqueMasteryGain {
    bool success{false};
    bool leveled{false};
    bool ranked{false};
    int previousLevel{0};
    int level{0};
    int previousRank{1};
    int rank{1};
    double experienceGained{0.0};
    std::string techniqueName;
    std::string message;
};

struct SkillAvailability {
    bool usable{true};
    std::string reason;
};

struct TechniqueCreationSpec {
    std::string name;
    std::string role{"offense"};
    std::string elementId;
    std::string combatStyleId;
    double physicalDamage{0.0};
    double soulDamage{0.0};
    double physicalDefense{0.0};
    double soulDefense{0.0};
    double physicalParry{0.0};
    double soulParry{0.0};
    double physicalEvade{0.0};
    double soulEvade{0.0};
    std::string defenseKind;
    double visualShare{0.0};
    double auditoryShare{0.0};
    double speed{1.0};
    double qiCost{0.0};
    double staminaCost{0.0};
};

// Owns per-character technique mastery and rank rules, and produces the
// effective combat stats used by both combat resolution and UI previews.
class TechniqueProgressionEngine {
public:
    TechniqueProgressionEngine(const registry::GameDataRegistry& data,
                               const registry::ItemRegistry& items,
                               const config::BalanceConfig& balance);
    // Without an item catalog, weapon checks degrade to slot occupancy.
    TechniqueProgressionEngine(const registry::GameDataRegistry& data,
                               const config::BalanceConfig& balance);

    core::TechniqueMasteryState masteryFor(const core::Character& character,
                                           const registry::TechniqueDefinition& technique) const;
    double experienceToNextLevel(const core::Character& character,
                                 const core::TechniqueMasteryState& state,
                                 int maxLevel) const;
    core::CombatSkill combatSkill(const core::Character& character,
                                  const registry::TechniqueDefinition& technique) const;
    SkillAvailability skillAvailability(const core::Character& character,
                                        const registry::TechniqueDefinition& technique) const;

    TechniqueMasteryGain awardUse(core::Character& character, const std::string& techniqueId);
    TechniqueMasteryGain awardTraining(core::Character& character, const std::string& techniqueId,
                                       double hours, double sessionXpFactor = 1.0);

    // Resolves a registry technique or one of the character's custom techniques.
    std::optional<registry::TechniqueDefinition> resolveTechnique(
        const core::Character& character, const std::string& techniqueId) const;
    int creationLevel(double accumulatedXp) const;
    double creationBudget(const core::Character& character) const;
    bool createTechnique(core::Character& character, const TechniqueCreationSpec& spec,
                         std::string& message, const bool* flawOverride = nullptr);
    bool deriveTechnique(core::Character& character, const std::string& sourceId,
                         const TechniqueCreationSpec& spec, std::string& message,
                         const bool* flawOverride = nullptr);
    // Manual study at maximum mastery rank-up (up to the manual cap) or flaw cure.
    bool studyManualAdvancement(core::Character& character, const std::string& techniqueId,
                                std::string& message);
    // Applies a manual's source quality on first learning: flaw roll from the
    // quality ladder plus starting mastery scaled by its learning multiplier.
    // Returns a "; flawed form" note (empty when the form is clean).
    std::string applyManualSourceQuality(core::Character& character,
                                         const std::string& techniqueId,
                                         const std::string& sourceQuality);

private:
    core::TechniqueMasteryState& ensureState(core::Character& character,
                                              const registry::TechniqueDefinition& technique) const;
    TechniqueMasteryGain awardExperience(core::Character& character,
                                         const registry::TechniqueDefinition& technique,
                                         double experience);
    bool createInternal(core::Character& character, const TechniqueCreationSpec& spec,
                        double budget, const std::string& derivedFromId,
                        std::string& message, const bool* flawOverride);

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry* items_{nullptr};
    const config::BalanceConfig& balance_;
    CultivationEngine cultivation_;
    mutable core::SeededRng* rng_{nullptr};
    mutable core::SeededRng localRng_;
    core::SeededRng& rngRef() const { return rng_ != nullptr ? *rng_ : localRng_; }

public:
    void bindRng(core::SeededRng* rng) {
        rng_ = rng;
        cultivation_.bindRng(rng);
    }
};

} // namespace terra::systems
