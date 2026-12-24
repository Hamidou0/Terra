#pragma once

#include "app/GameSession.h"
#include "components/SplitPane.h"
#include "core/Combat.h"
#include "registry/Definitions.h"

#include <string>
#include <vector>

namespace terra::ui {

class SparringScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);

private:
    enum class ActionKind {
        OffensiveTechnique,
        DefensiveTechnique,
        Reaction,
        QuickDefense,
        Flee
    };

    enum class Intent {
        Attack,
        Defend,
        Flee
    };

    enum class Phase {
        Phase1,
        Phase2,
        FleePrompt
    };

    struct ActionOption {
        std::string label;
        ActionKind kind{ActionKind::OffensiveTechnique};
        core::CombatAction reaction{core::CombatAction::Attack};
        const registry::TechniqueDefinition* technique{};
        bool unavailable{false};
        std::string unavailableReason;
    };

    struct LogLine {
        std::string text;
        bool failure{false};
        bool header{false};
        bool verboseTitle{false};
        bool verboseBody{false};
    };

    struct FloatingText {
        int side{1}; // 0 player card, 1 opponent card
        std::string text;
        double start{0.0};
        bool critical{false};
        bool miss{false};
    };

    void reset(app::GameSession& session);
    void buildActions(app::GameSession& session);
    void buildOpponentActions(app::GameSession& session);
    const core::Character* characterFor(const core::Combatant& fighter) const;
    core::CombatSkill skillFromTechnique(const app::GameSession& session,
                                         const core::Character& character,
                                         const registry::TechniqueDefinition& technique) const;
    ActionOption actionFor(int fighterIndex) const;
    ActionOption aiAction(app::GameSession& session, const core::Combatant& fighter) const;
    void awardStyleXp(app::GameSession& session);
    void buildPhase2Options(bool allowAttackThrough);
    void drawPhase2Panel(app::GameSession& session);
    void drawFleePanel(app::GameSession& session);
    void resolvePhase1(app::GameSession& session);
    void resolvePhase2(app::GameSession& session);
    void beginFleePrompt(app::GameSession& session, int runnerIndex);
    void resolveFleePrompt(app::GameSession& session, bool pursue);
    core::CombatResult executeAttack(app::GameSession& session, core::Combatant& attacker,
                                     core::Combatant& defender, const ActionOption& attack,
                                     const ActionOption* reaction, double damageScale);
    void recordRaw(const core::Combatant& attacker, const core::CombatResult& result);
    void addCombatFeedback(const core::CombatResult& result, bool attackerIsPlayer);
    void drawCombatFeedback();
    void awardCombatXp(app::GameSession& session, const core::Combatant& user,
                       const ActionOption* action, bool connected);
    void finishExchange(app::GameSession& session);
    void logExchange(app::GameSession& session);
    void restoreAfterRound(app::GameSession& session);
    bool checkBoutEnd();
    void log(const std::string& message, bool failure = false, bool header = false);
    void logVerboseBlock(const std::string& detail);
    void logExchangeState(app::GameSession& session);
    static std::string attackOutcome(const core::CombatResult& result);

    bool initialized_{false};
    bool active_{false};
    bool encounterOver_{false};
    // A real world encounter handed over from the pending-battle choice.
    bool duelActive_{false};
    bool duelFinished_{false};
    // Cached per round so the intent hint is stable and matches the AI's plan.
    ActionOption intentHintAction_;
    int intentHintRound_{-1};
    core::Combatant player_;
    core::Combatant opponent_;
    const core::Character* playerCharacter_{nullptr};
    const core::Character* opponentCharacter_{nullptr};
    std::string setupSignature_;
    std::string activeStyleId_;
    int trainerStyleLevel_{0};
    int styleUses_{0};
    bool styleAwarded_{false};
    double opponentQi_{10.0};
    double opponentDivineSense_{10.0};
    double opponentMaximumQi_{10.0};
    std::vector<registry::TechniqueDefinition> resolvedStorage_;
    std::vector<registry::TechniqueDefinition> weaponBasics_;
    std::vector<ActionOption> attackActions_;
    std::vector<ActionOption> defenseActions_;
    std::vector<ActionOption> opponentAttackActions_;
    std::vector<ActionOption> opponentDefenseActions_;
    std::vector<ActionOption> phase2Options_;
    Intent intent_{Intent::Attack};
    int attackIndex_{0};
    int defenseIndex_{0};
    int phase2Index_{0};
    int targetNodeIndex_{0};
    std::vector<std::string> targetNodeIds_;
    std::vector<std::string> targetNodeNames_;
    int round_{0};
    Phase phase_{Phase::Phase1};
    int pendingFaster_{-1};
    int pendingSlower_{-1};
    int pendingRunner_{-1};
    // Both-attack chain: each attack triggers a Phase 2 reaction; Attack
    // Through is offered only when chainAttackIndex_ == chainAttackTotal_.
    int chainAttackIndex_{1};
    int chainAttackTotal_{1};
    ActionOption roundActionPlayer_;
    ActionOption roundActionOpponent_;
    std::string actionDescPlayer_;
    std::string actionDescOpponent_;
    std::string actionResultPlayer_;
    std::string actionResultOpponent_;
    double exchangeHpPlayer_{0.0};
    double exchangeSoulPlayer_{0.0};
    double exchangeHpOpponent_{0.0};
    double exchangeSoulOpponent_{0.0};
    double rawDealtPhysicalPlayer_{0.0};
    double rawDealtSoulPlayer_{0.0};
    double rawDealtPhysicalOpponent_{0.0};
    double rawDealtSoulOpponent_{0.0};
    bool showRawDamage_{false};
    std::vector<LogLine> log_;
    std::vector<std::string> pendingVerbose_;
    bool scrollLog_{true};
    std::vector<FloatingText> floatingTexts_;
    float flashPlayer_{0.0f};
    float flashOpponent_{0.0f};
    std::string lastHitNode_;
    double lastHitTime_{-10.0};
    SplitPaneState combatSplit_;
    int groupFormationIndex_{0};
    int groupEnemyCount_{2};
};

} // namespace terra::ui
