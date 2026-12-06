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
                                            const std::string& elementId = {});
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
                                              double physical, double soul);
    terra::core::CombatResult reactToAttack(terra::core::Combatant& defender,
                                            terra::core::Combatant& attacker,
                                            terra::core::CombatAction reaction,
                                            double incomingPhysicalDamage,
                                            double incomingSoulDamage);
    double slowerAttackDamageScale(const terra::core::Combatant& faster,
                                   const terra::core::Combatant& slower);
    bool validAnatomyTarget(const terra::core::Combatant& target,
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
    double totalBodyDefense(const terra::core::Combatant& target) const;
    double totalSoulDefense(const terra::core::Combatant& target) const;
    double nodeCondition(const terra::core::Combatant& target, const std::string& nodeId) const;
    double armsCondition(const terra::core::Combatant& target) const;
    double legsCondition(const terra::core::Combatant& target) const;
    double elementalDamageMultiplier(const terra::core::Combatant& target,
                                     const std::string& elementId) const;
    double incomingPhysical(const terra::core::Combatant& attacker, double base) const;
    double evadeChance(const terra::core::Combatant& defender, const terra::core::Combatant& attacker) const;
    double parryChance(const terra::core::Combatant& defender, const terra::core::Combatant& attacker) const;
    void onAttackLanded(terra::core::Combatant& attacker, terra::core::Combatant& defender);
    void onDefenseSucceeded(terra::core::Combatant& defender, double gain);

    const config::BalanceConfig& balance_;
    mutable core::SeededRng* rng_{nullptr};
    mutable core::SeededRng localRng_;
    core::SeededRng& rngRef() const { return rng_ != nullptr ? *rng_ : localRng_; }
};

} // namespace terra::systems
