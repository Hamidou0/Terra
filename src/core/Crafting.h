#pragma once

#include "core/Economy.h"

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace terra::core {

// Multi-dimensional material quality. Composition and elemental resonance are
// deliberately stored elsewhere so that changing one does not rewrite another.
struct QualityProfile {
    std::string grade{"C"};
    double purity{0.8};
    double maturity{0.8};
    double contamination{0.0};
    double moisture{0.0};
    double damage{0.0};
    double structuralIntegrity{1.0};
    double spiritualCoherence{0.8};
};

struct MaterialProfile {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    // Major-realm power band and the broad knowledge list that identifies it.
    int tier{0};
    std::string rarity{"common"};
    std::string knowledgeListId;
    // Broad physical/spiritual makeup, normalized to 1.0 at load time.
    std::unordered_map<std::string, double> composition;
    // Behavioural/mechanical properties. Elemental resonance lives here, never
    // in composition.
    std::unordered_map<std::string, double> traits;
    QualityProfile quality;
    double potency{1.0};
    double spiritualDensity{0.0};
    double mass{1.0};
    std::string unit{"piece"};
    std::vector<std::string> tags;
    std::vector<std::string> roles;
    // Optional signature lineage id (e.g. "strength"); empty for shared
    // materials. Attribute-pill schematics may require a lineage.
    std::string signatureLineage;
};

struct MaterialLot {
    std::string materialId;
    double quantity{1.0};
    // Timeline placement 1..10000 (Phase K): earlier placements enter the
    // batch first; affects evaluation order and the batch fingerprint.
    double placement{5000.0};
};

struct TraitDefinition {
    std::string id;
    std::string name;
    std::string description;
    double maximum{10.0};
    bool hidden{false};
};

struct TraitInteractionDefinition {
    std::string id;
    std::string name;
    std::string firstTrait;
    std::string secondTrait;
    double firstThreshold{0.1};
    double secondThreshold{0.1};
    // Output channel written on the batch. Common channels are stability,
    // instability, durability, corruption, purification, and amplification.
    std::string channel{"stability"};
    double scale{1.0};
    // If true the second trait is consumed in proportion to the effect.
    bool consumesSecond{false};
    std::string consumesTrait;
};

struct OperationLosses {
    double massFraction{0.0};
    double potencyFraction{0.0};
    double spiritualFraction{0.0};
};

struct ProcessDefinition {
    std::string id;
    std::string name;
    std::string domain; // alchemy or forging
    double timeHours{0.5};
    // Amount/intensity range for this process. Amounts are compared against
    // schematic target ranges and also scale the operation's effects.
    double minimumAmount{1.0};
    double maximumAmount{10.0};
    double defaultAmount{5.0};
    std::string attribute{"dexterity"};
    std::string skill{"alchemy"};
    std::unordered_map<std::string, double> scoreWeights;
    std::unordered_map<std::string, double> compositionChanges;
    std::unordered_map<std::string, double> traitChanges;
    OperationLosses losses;
    std::vector<std::string> byproducts;
    // The operation may only run after at least one of these operations.
    std::vector<std::string> requiresAnyPrevious;
    // Broad operation class used by order-sensitive rules.
    std::string kind{"process"};
    bool heat{false};
    bool refines{false};
    bool consumesCatalyst{false};
    double volatileLossScale{0.0};
};

struct ExecutionScores {
    double accuracy{0.5};
    double timing{0.5};
    double stability{0.5};
    double precision{0.5};
    double qiBinding{0.5};
    double overwork{0.0};
};

struct ProcessPlan {
    std::vector<std::string> operations;
    // Parallel to operations. Missing entries use each process's default.
    std::vector<double> operationAmounts;
    ExecutionScores scores;
};

struct Range {
    double minimum{0.0};
    double maximum{0.0};
};

struct OutputFamilyDefinition {
    std::string id;
    std::string name;
    std::string category; // consumable, weapon, armor, material, byproduct
    Currency currency{Currency::SpiritStones};
    std::vector<std::string> properties;
    double maximumQualityBonus{0.25};
    double baseDurability{0.0};
    bool stackable{false};
};

struct SchematicDefinition {
    std::string id;
    std::string name;
    std::string family;
    std::string outputTemplate;
    Currency currency{Currency::SpiritStones};
    int tier{0};
    double difficulty{10.0};
    std::string requiredSkill{"alchemy"};
    int requiredLevel{1};
    // Attribute values expected for comfortable control of this recipe. The
    // crafting minigame scales with the worst ratio of actual to required.
    std::unordered_map<std::string, double> attributeRequirements;
    // 0 = sparse, 1 = partial, 2 = full. Recipes improve with practice.
    int detailLevel{2};
    bool revealsIngredients{true};
    bool revealsOperationOrder{true};
    bool revealsAmounts{true};
    std::unordered_map<std::string, Range> targetComposition;
    std::unordered_map<std::string, Range> targetTraits;
    std::unordered_map<std::string, Range> targetProperties;
    // Process ID -> preferred amount/intensity range. Closeness improves the
    // final fit; being outside the range weakens the result.
    std::unordered_map<std::string, Range> targetOperationAmounts;
    std::unordered_map<std::string, double> weights;
    // Hard gate: the batch must contain at least one lot whose material
    // carries each listed signature lineage. Empty for ordinary schematics.
    std::vector<std::string> requiredSignatureLineages;
};

struct Batch {
    std::vector<MaterialLot> lots;
    std::unordered_map<std::string, double> composition;
    std::unordered_map<std::string, double> traits;
    // Derived interaction channels and output-relevant values.
    std::unordered_map<std::string, double> properties;
    QualityProfile quality;
    double potency{0.0};
    double spiritualDensity{0.0};
    double mass{0.0};
    // Conservation baselines captured before processing.
    double inputMass{0.0};
    double inputPotency{0.0};
    double inputSpiritualDensity{0.0};
    QualityProfile inputQuality;
    std::vector<std::string> tags;
    std::vector<std::string> roles;
    std::vector<std::string> processHistory;
    std::vector<std::string> defects;
    std::vector<std::string> byproducts;
};

struct CraftedItemInstance {
    std::string instanceId;
    std::string family;
    std::string templateId;
    int tier{0};
    std::string rarity{"common"};
    int value{0};
    Currency currency{Currency::SpiritStones};
    std::unordered_map<std::string, double> attributeRequirements;
    std::string name;
    std::string qualityGrade;
    std::string creatorId;
    std::string fingerprint;
    // Free-craft results may be unidentified until appraised. The base name is
    // the canonical crafted name revealed by appraisal.
    bool unidentified{false};
    bool renamed{false};
    std::string baseName;
    std::string matchedSchematicId;
    QualityProfile quality;
    std::unordered_map<std::string, double> traits;
    std::unordered_map<std::string, double> properties;
    std::unordered_map<std::string, double> traitsGranted;
    std::unordered_map<std::string, double> stats;
    std::vector<std::string> defects;
    std::vector<std::string> processHistory;
    int durability{0};
    int maximumDurability{0};
};

struct ExperimentRecord {
    std::string schematicId;
    std::string family;
    std::string fingerprint;
    bool success{false};
    std::string explanation;
    std::vector<std::string> byproducts;
    std::vector<std::string> defects;
};

struct AutoCraftProgress {
    int successes{0};
    double averageFocus{0.0};
    double averageQuality{0.0};
    double efficiency{0.0};
    bool unlocked{false};
};

struct CraftingKnowledgeState {
    std::vector<std::string> discoveredSchematics;
    // Item/schematic names learned through appraisal. This does not grant the
    // recipe, only the identity of the crafted result.
    std::vector<std::string> identifiedTemplates;
    std::vector<std::string> observedMaterialTraits;
    std::vector<std::string> knownMaterials;
    // Materials physically acquired at least once. Learning a knowledge list
    // only identifies encountered materials, not the whole world.
    std::vector<std::string> encounteredMaterials;
    std::vector<std::string> learnedKnowledgeLists;
    // Successful crafts per schematic, used for recipe evolution and batch
    // mode. recipeLevels is the effective detail bonus earned by practice.
    std::unordered_map<std::string, int> recipeCrafts;
    std::unordered_map<std::string, int> recipeLevels;
    std::vector<ExperimentRecord> experiments;
    // Keyed by schematic ID.
    std::unordered_map<std::string, AutoCraftProgress> autoCraft;
    int alchemyLevel{1};
    int forgingLevel{1};
    double alchemyExperience{0.0};
    double forgingExperience{0.0};
};

// Persistable in-progress work. The evaluator can resume from the stored batch
// and next operation without replaying already-applied steps.
struct PausedBatch {
    std::string schematicId;
    std::string domain;
    std::vector<MaterialLot> lots;
    ProcessPlan plan;
    std::size_t nextOperation{0};
    Batch batch;
    ExecutionScores scores;
};

struct CraftingState {
    CraftingKnowledgeState knowledge;
    CraftingKnowledgeState checkpointKnowledge;
    std::vector<CraftedItemInstance> craftedItems;
    std::vector<PausedBatch> pausedBatches;
    int nextInstanceNumber{1};
    int evaluatorVersion{1};
};

struct CraftRequest {
    std::vector<MaterialLot> lots;
    std::string schematicId;
    // Free craft has no selected schematic; the evaluator matches the finished
    // batch against known recipes and produces an unknown result if close.
    bool freeCraft{false};
    std::string domain{"alchemy"};
    ProcessPlan plan;
    std::string creatorId{"player"};
    double skillLevel{1.0};
    double insight{1.0};
    double divineSense{1.0};
    double fireAffinity{1.0};
    double qiControl{1.0};
    // Major-realm tier of the crafter, used to price above-realm danger.
    int realmTier{0};
};

struct CraftResult {
    bool valid{false};
    bool success{false};
    std::string error;
    std::string failureReason;
    std::string family;
    std::string outcome;
    double fit{0.0};
    double amountFit{1.0};
    bool freeCraft{false};
    bool unknown{false};
    std::string matchedSchematicId;
    std::vector<std::string> feedback;
    Batch batch;
    CraftedItemInstance item;
    std::vector<std::string> defects;
    std::vector<std::string> byproducts;
    std::string fingerprint;
};

struct AlchemyParameters {
    double focusRadius{0.18};
    double focusSpeed{1.0};
    double jitter{0.2};
    double durationSeconds{8.0};
    double failureThreshold{0.5};
    double volatility{0.0};
    double stability{0.5};
    double difficulty{1.0};
    double materialPurity{0.8};
    double qiControl{1.0};
    double fireAffinity{1.0};
    double materialToxicity{0.0};
    double spiritualDensity{1.0};
    double schematicFit{0.5};
    double baseGradeValue{0.5};
    double materialQualityBonus{0.0};
    double defectPenalty{0.0};
};

struct AlchemyResult {
    bool success{false};
    double focusScore{0.0};
    double purity{0.0};
    double gradeValue{0.0};
    std::string grade;
    bool backlash{false};
    std::string failureReason;
};

struct SmeltParameters {
    int timelineMaximum{10000};
    int windowStart{6200};
    int windowEnd{7400};
    double fireWindowBonus{0.0};
    double qiControlBonus{0.0};
    double volatility{0.0};
    double contamination{0.0};
};

struct SmeltResult {
    bool inWindow{false};
    bool early{false};
    bool late{false};
    double compositionGain{0.0};
    double impurity{0.0};
    double essenceLoss{0.0};
    double brittleness{0.0};
    double slag{0.0};
};

struct HammerParameters {
    int requiredStrikes{5};
    int zoneWidth{3};
    double overworkPenalty{0.10};
    double toughness{0.5};
    double contamination{0.0};
    double hardness{0.5};
    double strength{1.0};
    double dexterity{1.0};
    double forgingSkill{1.0};
    double sweepSpeed{1.0};
};

struct HammerResult {
    bool success{false};
    double score{0.0};
    double impurityRemoved{0.0};
    double hardnessGain{0.0};
    double brittleness{0.0};
    double structuralDamage{0.0};
};

struct RuneParameters {
    double itemResonance{0.0};
    double runeResonance{0.0};
    double capacity{1.0};
    double runeEssence{1.0};
    double qiBinding{0.5};
    double corruption{0.0};
    double volatility{0.0};
};

struct RuneResult {
    bool bound{false};
    bool fractured{false};
    double integrity{0.0};
    std::string failureReason;
};

struct QuenchParameters {
    double timingAccuracy{0.5};
    double mediumCompatibility{0.5};
    double heatTolerance{0.5};
    double volatility{0.0};
    double hardness{0.5};
    double elasticity{0.5};
    double runeBinding{0.0};
};

struct QuenchResult {
    bool cracked{false};
    double hardnessLocked{0.0};
    double elasticityLocked{0.0};
    double runeIntegrity{0.0};
    double overquenchPenalty{0.0};
};

struct ForgingResult {
    bool success{false};
    double score{0.0};
    double quality{0.0};
    std::string grade;
    std::vector<std::string> defects;
    SmeltResult smelt;
    HammerResult hammer;
    RuneResult rune;
    QuenchResult quench;
};

} // namespace terra::core
