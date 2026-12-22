#pragma once

#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

#include <string>
#include <unordered_map>

namespace terra::systems {

// Output channels for a body. Strength/dexterity are weighted physical sums;
// visual/auditory are the Head's gated sensory outputs; soul is the weighted
// sum over soul nodes (Soul Sea).
struct WeightedOutput {
    double strength{0.0};
    double dexterity{0.0};
    double visual{0.0};
    double auditory{0.0};
    double soul{0.0};
};

// Data-derived anatomy progression channels (not global attributes).
bool isAnatomyProgressionChannel(const std::string& channel);
double effectiveVisualPerception(const core::Character& character);
double effectiveAuditoryPerception(const core::Character& character);
double effectiveVisualPerception(const core::Combatant& combatant);
double effectiveAuditoryPerception(const core::Combatant& combatant);
double effectiveSoulSeaOutput(const core::Character& character);
double effectiveSoulSeaOutput(const core::Combatant& combatant);

// Condition curve applied once to every part output.
double anatomyConditionCurve(double conditionFraction);

// Per-part training/output helpers (plan v4 §2-4).
// maximumIntegrity = 50 * (1 + healthTraining * 0.004) for physical nodes;
// recompute preserves each part's condition fraction.
void recomputePartMaxima(core::Character& character);
double partCondition(const core::AnatomyNodeState& node);
double partStrengthOutput(const core::Character& character,
                          const core::AnatomyNodeState& node);
double partDexterityOutput(const core::Character& character,
                           const core::AnatomyNodeState& node);

// Presentation-only global means written back into the stored attributes.
void refreshPresentationAttributes(core::Character& character);
double presentationAttributeValue(const core::Character& character,
                                  const std::string& attributeId);

// Weighted part outputs for a skill/action profile. Missing parts contribute
// 0 (weights are not renormalized); zero stored outputs fall back to the
// stored global attribute value (legacy/manual characters).
WeightedOutput weightedOutput(
    const core::Character& character,
    const std::unordered_map<std::string, double>& strengthWeights,
    const std::unordered_map<std::string, double>& dexterityWeights,
    const std::unordered_map<std::string, double>* soulWeights = nullptr);
WeightedOutput weightedOutput(
    const core::Combatant& combatant,
    const std::unordered_map<std::string, double>& strengthWeights,
    const std::unordered_map<std::string, double>& dexterityWeights,
    const std::unordered_map<std::string, double>* soulWeights = nullptr);

// Mean output across present parts (ratio checks, AI). Falls back to the
// combatant's flat strength/dexterity fields when no output maps exist.
double meanCombatantOutput(const core::Combatant& combatant, bool strength);
// Adjust a combatant's anatomy output maps and scalar stat so its mean
// strength/dexterity output equals targetMean (used by training/debug stat
// normalization and the Debug Combat sandbox).
void setCombatantMeanOutput(core::Combatant& combatant, bool strength, double targetMean);
// Raise a combatant's strength/dexterity mean output to at least
// referenceMean * ratio by scaling its anatomy output maps.
void ensureCombatantMeanOutputAtLeast(core::Combatant& combatant,
                                      const core::Combatant& reference,
                                      bool strength, double ratio);

// physical% for a combatant from its anatomy maps (vitality map or defaults).
double combatantPhysicalFraction(const core::Combatant& combatant);

// Routes physical XP to parts: explicit shares win (normalized over present
// physical nodes), otherwise an even split across all present physical
// parts. Method gain multipliers (global + per-part) apply on top. Returns
// the presentation-attribute value gained for the channel.
double awardPhysicalXp(core::Character& character, const std::string& channel,
                      double xp,
                      const std::unordered_map<std::string, double>& shares,
                      const registry::GameDataRegistry& data);

// Direct value-point gains (breakthroughs): strength/dexterity points split
// by shares (even fallback), constitution points become health training.
void awardPhysicalValue(core::Character& character, const std::string& channel,
                        double points,
                        const std::unordered_map<std::string, double>& shares,
                        const registry::GameDataRegistry& data);

// Routes XP to anatomy-derived channels: visual_perception/auditory_perception
// train Head outputs (gated by Head/eyes/ears), soul_sea trains Soul Sea.
// Uses the shared method multiplier helper (including soulParts for soul).
double awardAnatomyChannelXp(core::Character& character, const std::string& channel,
                             double xp, const registry::GameDataRegistry& data);

// Default action profiles (plan v4 §3.1/§8).
std::unordered_map<std::string, double> lockpickDexterityWeights();
std::unordered_map<std::string, double> carryStrengthWeights();
std::unordered_map<std::string, double> stealthDexterityWeights();

} // namespace terra::systems
