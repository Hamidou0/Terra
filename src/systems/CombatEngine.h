#pragma once

#include "config/BalanceConfig.h"
#include "core/Combat.h"
#include "core/Inventory.h"
#include "core/Rng.h"

namespace terra::systems {

struct DamageApplication {
    double physicalApplied{0.0};
    double soulApplied{0.0};
    double targetMultiplier{1.0};
    double physicalBeforeArmor{0.0};
    double soulBeforeArmor{0.0};
    double physicalAbsorbed{0.0};
    double soulAbsorbed{0.0};
    int armorDurabilityLost{0};
    std::string armorSlots;
    std::string node;
    bool fallback{false};
    std::string spillNode;
    double spillAmount{0.0};
    double preHitCondition{1.0};
    bool armorCoveredBeforeHit{false};
    double bleedApplied{0.0};
    std::string toxinAppliedType;
    double toxinApplied{0.0};
};

struct ReactionChancePreview {
    bool physicalActive{false};
    bool soulActive{false};
    bool usesTechnique{false};
    double physicalRating{0.0};
    double physicalPressure{0.0};
    double physicalChance{0.0};
    double soulRating{0.0};
    double soulPressure{0.0};
    double soulChance{0.0};
};

class CombatEngine {
public:
    explicit CombatEngine(const config::BalanceConfig& balance) : balance_(balance) {}

    terra::core::CombatResult resolveAttack(terra::core::Combatant& attacker,
                                            terra::core::Combatant& defender,
                                            terra::core::CombatAction reaction,
                                            double basePhysicalDamage,
                                            double baseSoulDamage,
                                            double damageScale = 1.0,
                                            const std::string& elementId = {},
                                            const terra::core::CombatSkill* skill = nullptr);
    bool canCatchFleeing(const terra::core::Combatant& runner,
                         const terra::core::Combatant& pursuer) const;
    double fleeCatchChance(const terra::core::Combatant& runner,
                           const terra::core::Combatant& pursuer) const;
    // Resolves a pursuer's decision to chase. Applies the guaranteed critical
    // hit when caught; returns playerEscaped=true when the runner gets away.
    terra::core::CombatResult resolveFleeCatch(terra::core::Combatant& runner,
                                               terra::core::Combatant& pursuer);
    terra::core::CombatResult useOffensiveSkill(terra::core::Combatant& attacker,
                                                terra::core::Combatant& defender,
                                                const terra::core::CombatSkill& skill,
                                                terra::core::CombatAction reaction,
                                                double damageScale = 1.0);
    // Offensive skill resolved through the defender's selected reaction
    // (including a learned Parry/Evade technique when supplied). Used by the
    // auto-bout AI so learned reactions and weak fallback both apply.
    terra::core::CombatResult useOffensiveSkillWithReaction(
                                                terra::core::Combatant& attacker,
                                                terra::core::Combatant& defender,
                                                const terra::core::CombatSkill& skill,
                                                terra::core::CombatAction reaction,
                                                const terra::core::CombatSkill* reactionSkill,
                                                double damageScale = 1.0);
    // Debug/sandbox helpers: check and pay a technique's resource cost without
    // applying its damage. The caller then resolves the attack against the
    // defender's chosen reaction.
    bool canAfford(const terra::core::Combatant& user, const terra::core::CombatSkill& skill) const;
    bool spendSkillCost(terra::core::Combatant& user, const terra::core::CombatSkill& skill);
    terra::core::CombatResult resolveAttackAgainstDefense(terra::core::Combatant& attacker,
                                                          terra::core::Combatant& defender,
                                                          const terra::core::CombatSkill& attack,
                                                          const terra::core::CombatSkill& defense,
                                                          double damageScale = 1.0);
    terra::core::CombatResult useDefensiveSkill(terra::core::Combatant& defender,
                                                terra::core::Combatant& attacker,
                                                const terra::core::CombatSkill& skill,
                                                double incomingPhysicalDamage,
                                                double incomingSoulDamage);
    terra::core::CombatResult useQuickDefense(terra::core::Combatant& defender,
                                              terra::core::Combatant& attacker,
                                              const terra::core::CombatSkill& skill,
                                              double incomingPhysicalDamage,
                                              double incomingSoulDamage);
    double restoreQiAfterRound(terra::core::Combatant& fighter, double maximumQi);
    // Restores a fraction of maximum Physical Stamina. Defense-versus-defense
    // exchanges raise the recovered amount by the configured percentage bonus.
    double restoreStaminaAfterRound(terra::core::Combatant& fighter, bool defenseVsDefense);
    terra::core::CombatResult performBasicDefense(terra::core::Combatant& defender,
                                                  double incomingPhysicalDamage,
                                                  double incomingSoulDamage,
                                                  const std::string& anatomyNode = "torso");
    terra::core::CombatResult resolveReaction(terra::core::Combatant& defender,
                                              terra::core::Combatant& attacker,
                                              terra::core::CombatAction reaction,
                                              double physical, double soul,
                                              const terra::core::CombatSkill* reactionSkill = nullptr);
    terra::core::CombatResult reactToAttack(terra::core::Combatant& defender,
                                            terra::core::Combatant& attacker,
                                            terra::core::CombatAction reaction,
                                            double incomingPhysicalDamage,
                                            double incomingSoulDamage,
                                            const terra::core::CombatSkill* reactionSkill = nullptr);
    // Pure forecast of Parry/Evade component contests; does not spend
    // resources or consume RNG.
    ReactionChancePreview previewReaction(const terra::core::Combatant& defender,
                                          const terra::core::Combatant& attacker,
                                          terra::core::CombatAction reaction,
                                          double physical, double soul,
                                          const terra::core::CombatSkill* reactionSkill = nullptr) const;
    double reactionContestChance(double rating, double pressure,
                                 double floorChance, double capChance) const;
    double slowerAttackDamageScale(const terra::core::Combatant& faster,
                                   const terra::core::Combatant& slower);
    bool validAnatomyTarget(const terra::core::Combatant& target,
                            const std::string& nodeId) const;
    // Aimable attack targets exist and are physical/non-soul. Regions stay
    // aimable even at zero health because they route through spill.
    bool isAimableAnatomyTarget(const terra::core::Combatant& target,
                                const std::string& nodeId) const;
    bool isRegionNode(const terra::core::Combatant& target,
                      const std::string& nodeId) const;
    bool isNodeDisabled(const terra::core::Combatant& target,
                        const std::string& nodeId) const;
    std::string deterministicAnatomyTarget(const terra::core::Combatant& target) const;
    std::string recommendedAnatomyTarget(const terra::core::Combatant& target) const;
    double targetingSpeedMultiplier(const terra::core::Combatant& target,
                                    const std::string& nodeId) const;
    double targetedHitChance(const terra::core::Combatant& attacker,
                             const terra::core::Combatant& defender,
                             const std::string& nodeId) const;
    // Deterministic testing hook for targeting/evasion/parry rolls.
    void seedRandom(unsigned int seed);
    void bindRng(core::SeededRng* rng) { rng_ = rng; }

private:
    DamageApplication applyDamage(terra::core::Combatant& target, double physical, double soul,
                                  const std::string& anatomyNode);
    std::string resolveTargetedNode(terra::core::Combatant& attacker,
                                    const terra::core::Combatant& defender,
                                    const std::string& requested, bool& redirected) const;
    std::string anatomyName(const terra::core::Combatant& target, const std::string& nodeId) const;
    double totalBodyDefense(const terra::core::Combatant& target,
                            const std::string& nodeId) const;
    double totalSoulDefense(const terra::core::Combatant& target,
                            const std::string& nodeId) const;
    double nodeCondition(const terra::core::Combatant& target, const std::string& nodeId) const;
    double armsCondition(const terra::core::Combatant& target) const;
    double legsCondition(const terra::core::Combatant& target) const;
    double elementalDamageMultiplier(const terra::core::Combatant& target,
                                     const std::string& elementId) const;
    double incomingPhysical(const terra::core::Combatant& attacker, double base) const;
    double evadeChance(const terra::core::Combatant& defender, const terra::core::Combatant& attacker) const;
    double parryChance(const terra::core::Combatant& defender, const terra::core::Combatant& attacker) const;
    void onAttackLanded(terra::core::Combatant& attacker, terra::core::Combatant& defender);
    // A miss or fully negated blow builds offensive momentum for the attacker
    // and defensive poise for the defender, but no momentum for the defender.
    void onAttackFailed(terra::core::Combatant& attacker, terra::core::Combatant& defender);
    void onDefenseSucceeded(terra::core::Combatant& defender, double gain);

    // Pending blood-strike context for the next applyDamage call (set by the
    // offensive-skill entry points, consumed inside applyDamage).
    struct PendingBloodStrike {
        const terra::core::CombatSkill* skill{nullptr};
        terra::core::Combatant* attacker{nullptr};
        double bleedApplied{0.0};
        std::string toxinAppliedType;
        double toxinApplied{0.0};
        double bloodCostSelf{0.0};
        double bloodRestoredSelf{0.0};
    };
    mutable PendingBloodStrike pendingBlood_;
    void applyPendingBloodStrike(terra::core::Combatant& target, DamageApplication& result);
    double bloodDelta(const terra::core::Combatant& combatant) const;

    const config::BalanceConfig& balance_;
    mutable core::SeededRng* rng_{nullptr};
    mutable core::SeededRng localRng_;
    core::SeededRng& rngRef() const { return rng_ != nullptr ? *rng_ : localRng_; }
};

} // namespace terra::systems
