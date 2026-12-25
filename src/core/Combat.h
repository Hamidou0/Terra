#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

enum class CombatAITier { Novice, Trained, Tactical, Genius };

struct CombatArmorLayer {
    std::string slot;
    std::string itemId;
    int durability{0};
    int maximumDurability{0};
    double physicalReductionPercent{0.0};
    double physicalAbsorptionCap{0.0};
    double soulReductionPercent{0.0};
    double soulAbsorptionCap{0.0};
    double physicalFlatDefense{0.0};
    double soulFlatDefense{0.0};
    // Per-anatomy coverage weights. Empty means legacy/synthetic full-body
    // coverage for every target node.
    std::unordered_map<std::string, double> coverage;
};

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
    // Momentum flip streak and consecutive-defense poise (Phase J).
    int momentumFlipStreak{0};
    double lastMomentumDelta{0.0};
    int consecutiveDefenses{0};
    // Unique anatomy special functions (wings/tail/horns/third eye).
    double specialEvadeBonus{0.0};
    double specialParryBonus{0.0};
    double specialSoulDefenseBonus{0.0};
    int staggeredTurns{};
    // Per-node live condition and outputs. No-health nodes such as Meridians
    // are intentionally absent from anatomyHealth/anatomyMaximumHealth.
    std::unordered_map<std::string, double> anatomyHealth;
    std::unordered_map<std::string, double> anatomyMaximumHealth;
    std::unordered_map<std::string, double> anatomyWeights;
    std::unordered_map<std::string, bool> anatomySoulNodes;
    std::unordered_map<std::string, bool> anatomyCritical;
    std::unordered_map<std::string, bool> anatomyInternal;
    std::unordered_map<std::string, bool> anatomyProtectedByTorso;
    // Generic protection parent for protected children (heart/lungs -> torso,
    // eyes/ears -> head). Empty for unprotected nodes and regions.
    std::unordered_map<std::string, std::string> anatomyProtectedBy;
    std::unordered_map<std::string, bool> anatomySecondary;
    std::unordered_map<std::string, bool> anatomyDismemberable;
    std::unordered_map<std::string, bool> anatomyRegion;
    std::unordered_map<std::string, std::string> anatomyNames;
    // v4 anatomy-output model: vitality weights + per-part outputs (live
    // combat copies; owners sync from these after each exchange).
    std::unordered_map<std::string, double> anatomyVitality;
    std::unordered_map<std::string, double> anatomyStrengthOutputs;
    std::unordered_map<std::string, double> anatomyDexterityOutputs;
    std::unordered_map<std::string, double> anatomyVisualOutputs;
    std::unordered_map<std::string, double> anatomyAuditoryOutputs;
    std::unordered_map<std::string, double> anatomySoulOutputs;
    // Full-condition per-node defense bases. Live defense applies node health
    // condition once at resolution time.
    std::unordered_map<std::string, double> anatomyBodyDefense;
    std::unordered_map<std::string, double> anatomySoulDefense;
    std::unordered_map<std::string, bool> anatomyTargetable;
    std::unordered_map<std::string, bool> anatomyHealthPool;
    std::unordered_map<std::string, bool> anatomyBloodNodes;
    std::unordered_map<std::string, bool> anatomyDismembered;
    std::unordered_map<std::string, bool> anatomyDestroyed;
    std::unordered_map<std::string, double> activeTargetingBonuses;
    // Relative combat strength used by perception/concealment checks.
    double powerRating{0.0};
    int realmRank{0};
    std::unordered_map<std::string, double> elementalResistance;
    std::unordered_map<std::string, double> anatomyTargetingFactor;
    std::unordered_map<std::string, double> anatomyTargetDamageMultiplier;
    std::unordered_map<std::string, double> anatomyTargetHitChance;
    std::unordered_map<std::string, double> anatomyTargetSpeedMultiplier;
    std::string targetAnatomy{"torso"};
    double* sharedCurrentQi{};
    // Pointer to the owner's persistent Divine Sense pool current value.
    double* sharedDivineSense{};
    double qiRecoveryPerRound{1.0};
    double meridianQuality{1.0};
    // Equipment-derived combat values, populated from the character loadout.
    double armorPhysicalReductionPercent{};
    double armorPhysicalAbsorptionCap{};
    double armorSoulReductionPercent{};
    double armorSoulAbsorptionCap{};
    int armorDurability{};
    int armorMaximumDurability{};
    double armorFlatPhysicalDefense{};
    double armorFlatSoulDefense{};
    int pendingArmorDurabilityLoss{};
    std::vector<CombatArmorLayer> armorLayers;
    std::unordered_map<std::string, int> pendingArmorDurabilityLossBySlot;
    CombatAITier aiTier{CombatAITier::Novice};
    bool alive{true};
    // Live blood/toxin state (v56): blood pool mirrors anatomyHealth["blood"];
    // factors snapshot at combatant creation so mid-bout changes apply delta.
    std::unordered_map<std::string, double> bloodLossByPart;
    std::unordered_map<std::string, std::unordered_map<std::string, double>> toxinsByPart;
    double agingFactor{1.0};
    double bloodFactorAtCreation{1.0};
    double bloodPercentLive() const {
        const auto health = anatomyHealth.find("blood");
        if (health == anatomyHealth.end()) return 1.0;
        const auto maximum = anatomyMaximumHealth.find("blood");
        const double maxHealth = maximum == anatomyMaximumHealth.end()
            ? 0.0 : maximum->second;
        return maxHealth > 0.0 ? health->second / maxHealth : 1.0;
    }
};

struct CombatSkill {
    std::string id;
    std::string name;
    bool defensive{false};
    double physicalDamage{};
    double soulDamage{};
    double physicalDefense{};
    double soulDefense{};
    // Reaction ratings (already scaled by mastery/rank/element/channel output).
    double physicalParry{};
    double soulParry{};
    double physicalEvade{};
    double soulEvade{};
    // guard | parry | evade | empty for non-defense.
    std::string defenseKind;
    double qiCost{};
    double staminaCost{};
    double divineSenseCost{};
    double speed{};
    std::string elementId;
    // Effective combat style after weapon/technique resolution.
    std::string combatStyleId;
    std::unordered_map<std::string, double> targetingBonuses;
    double quickDefenseAttributeRequirement{0.7};
    // Anatomy gate: below the configured limb threshold the technique/weapon
    // cannot be used. Effective stats may also be scaled by the weakest
    // required limb's condition.
    bool anatomyUsable{true};
    double anatomyCondition{1.0};
    std::string anatomyBlockReason;
    // Blood/toxin strike effects (v56), from technique + weapon profile.
    double bleedChance{0.0};
    double bleedAmount{0.0};
    std::string toxinType;
    double toxinChance{0.0};
    double toxinAmount{0.0};
    double bloodCostPercent{0.0};
    double bloodRestorePercent{0.0};
    double bloodDrainPercent{0.0};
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
    std::string detail;
    // UI feedback metadata. These do not change combat math.
    std::string anatomyNode;
    double targetMultiplier{1.0};
    bool critical{false};
    bool missed{false};
    bool blocked{false};
    bool evaded{false};
    bool redirected{false};
    double physicalBeforeArmor{};
    double soulBeforeArmor{};
    double physicalAbsorbed{};
    double soulAbsorbed{};
    // Region spillover feedback: child node and amount bled from the parent.
    std::string spillNode;
    double spillAmount{};
    // Blood/toxin strike feedback (v56).
    bool armorCoveredBeforeHit{false};
    double bleedApplied{};
    std::string toxinAppliedType;
    double toxinApplied{};
    double bloodCostSelf{};
    double bloodRestoredSelf{};
};

struct CombatTurnState {
    CombatAction selectedAction{CombatAction::Endure};
    double pendingPhysicalDamage{};
    double pendingSoulDamage{};
    bool awaitingReaction{};
};

enum class AnatomyPart { Head, Torso, Arm, Leg };

} // namespace terra::core
