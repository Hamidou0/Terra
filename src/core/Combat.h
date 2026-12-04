#pragma once

#include <string>
#include <unordered_map>

namespace terra::core {

enum class CombatAITier { Novice, Trained, Tactical, Genius };

struct Combatant {
    std::string name;
    double physicalHp{100.0};
    double maximumPhysicalHp{100.0};
    double soulHp{100.0};
    double maximumSoulHp{100.0};
    double bodyDefense{5.0};
    double soulDefense{5.0};
    double strength{5.0};
    double speed{5.0};
    double physicalStamina{100.0};
    double maximumPhysicalStamina{100.0};
    double dexterity{5.0};
    double momentum{};
    int staggeredTurns{};
    std::unordered_map<std::string, double> anatomyHealth;
    std::unordered_map<std::string, double> anatomyMaximumHealth;
    std::unordered_map<std::string, double> anatomyWeights;
    std::unordered_map<std::string, bool> anatomySoulNodes;
    std::string targetAnatomy{"torso"};
    double* sharedCurrentQi{};
    double qiRecoveryPerRound{1.0};
    // Equipment-derived combat values, populated from the character loadout.
    double armorPhysicalReductionPercent{};
    double armorPhysicalAbsorptionCap{};
    double armorSoulReductionPercent{};
    double armorSoulAbsorptionCap{};
    int armorDurability{};
    int armorMaximumDurability{};
    int pendingArmorDurabilityLoss{};
    CombatAITier aiTier{CombatAITier::Novice};
    bool alive{true};
};

struct CombatSkill {
    std::string id;
    std::string name;
    bool defensive{false};
    double physicalDamage{};
    double soulDamage{};
    double physicalDefense{};
    double soulDefense{};
    double qiCost{};
    double staminaCost{};
    double speed{};
    double quickDefenseAttributeRequirement{0.7};
};

struct CombatAIChoice {
    CombatSkill skill;
    bool valid{};
};

enum class CombatAction { Attack, AttackThrough, Defend, Evade, Parry, QuickDefense, Endure, Flee };

struct CombatResult {
    std::string message;
    double physicalDamage{};
    double soulDamage{};
    bool combatEnded{};
    bool playerEscaped{};
    // True when the acting technique/reaction succeeded on its own terms.
    // A successful Evade or Parry can still take chip damage, so callers must
    // not infer success from damage alone.
    bool succeeded{};
    // True when an executed offensive technique connected with the target even
    // if the target's defense reduced the resulting damage to zero. An avoided
    // or interrupted attack is not connected.
    bool attackConnected{};
    // True when an executed defensive technique actually met an incoming
    // attack. It remains true when some damage gets through, but false when the
    // defense was not executed or fell back to a basic defense.
    bool defenseApplied{};
};

struct CombatTurnState {
    CombatAction selectedAction{CombatAction::Endure};
    double pendingPhysicalDamage{};
    double pendingSoulDamage{};
    bool awaitingReaction{};
};

enum class AnatomyPart { Head, Torso, Arm, Leg };

} // namespace terra::core
