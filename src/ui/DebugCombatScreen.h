#pragma once

#include "app/GameSession.h"
#include "components/SplitPane.h"
#include "core/Combat.h"
#include "registry/Definitions.h"

#include <string>
#include <vector>

namespace terra::ui {

class DebugCombatScreen {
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
    };

    struct LogLine {
        std::string text;
        bool failure{false};
        bool header{false};
        bool verboseTitle{false};
        bool verboseBody{false};
    };

    void ensureInitialized(app::GameSession& session);
    void buildActions(const app::GameSession& session);
    void resetFighters(app::GameSession& session);
    void rebuildTargetLists();
    void drawFighterPanel(const app::GameSession& session, const char* id, core::Combatant& fighter,
                          Intent& intent, int& attackIndex, int& defenseIndex, bool& aiControlled,
                          int& aiTier, char* nameBuffer, char* targetBuffer, double& qi,
                          double& maximumQi, bool actionsLocked);
    void drawActionCombo(const char* label, int& index, const std::vector<ActionOption>& options);
    void drawActionDetails(const app::GameSession& session, const ActionOption& option) const;
    void drawPhase2Panel(app::GameSession& session);
    void drawFleePanel(app::GameSession& session);
    ActionOption aiAction(app::GameSession& session, const core::Combatant& fighter) const;
    ActionOption actionFor(int fighterIndex) const;
    core::CombatSkill skillFrom(const app::GameSession& session,
                                const registry::TechniqueDefinition& technique) const;
    bool isOffensive(const ActionOption& option) const;
    void buildPhase2Options(bool allowAttackThrough);
    void resolvePhase1(app::GameSession& session, bool forceBothAI);
    void resolvePhase2(app::GameSession& session);
    void beginFleePrompt(app::GameSession& session, int runnerIndex);
    void resolveFleePrompt(app::GameSession& session, bool pursue);
    void resolveAttackVersusDefense(app::GameSession& session, int attackerIndex, int defenderIndex);
    core::CombatResult executeAttack(app::GameSession& session, core::Combatant& attacker,
                                     core::Combatant& defender, const ActionOption& attack,
                                     const ActionOption* reaction, double damageScale);
    void recordRaw(const core::Combatant& attacker, const core::CombatResult& result);
    void awardCombatXp(app::GameSession& session, const core::Combatant& user,
                       const ActionOption* action, bool connected);
    void finishExchange(app::GameSession& session);
    void logExchange(app::GameSession& session);
    void logVerboseBlock(const std::string& detail);
    void logExchangeState(app::GameSession& session);
    void log(const std::string& line, bool failure = false, bool header = false);
    void scrollToBottom();
    static std::string attackOutcome(const core::CombatResult& result);

    bool initialized_{false};
    std::vector<registry::TechniqueDefinition> weaponBasics_;
    std::vector<ActionOption> attackActions_;
    std::vector<ActionOption> defenseActions_;
    std::vector<ActionOption> phase2Options_;
    core::Combatant fighterA_;
    core::Combatant fighterB_;
    Intent intentA_{Intent::Attack};
    Intent intentB_{Intent::Attack};
    int attackIndexA_{0};
    int attackIndexB_{0};
    int defenseIndexA_{0};
    int defenseIndexB_{0};
    int phase2Index_{0};
    bool aiA_{false};
    bool aiB_{false};
    int aiTierA_{0};
    int aiTierB_{0};
    int round_{1};
    Phase phase_{Phase::Phase1};
    int pendingFaster_{-1};
    int pendingSlower_{-1};
    int pendingRunner_{-1};
    bool pendingSlowerAI_{false};
    int chainAttackIndex_{1};
    int chainAttackTotal_{1};
    ActionOption roundActionA_;
    ActionOption roundActionB_;
    std::string actionDescA_;
    std::string actionDescB_;
    std::string actionResultA_;
    std::string actionResultB_;
    double exchangeHpA_{0.0};
    double exchangeSoulA_{0.0};
    double exchangeHpB_{0.0};
    double exchangeSoulB_{0.0};
    double rawDealtPhysicalA_{0.0};
    double rawDealtSoulA_{0.0};
    double rawDealtPhysicalB_{0.0};
    double rawDealtSoulB_{0.0};
    bool encounterOver_{false};
    bool showRawDamage_{false};
    bool scrollLog_{false};
    std::vector<LogLine> logLines_;
    std::vector<std::string> pendingVerbose_;
    char nameA_[64]{"Fighter A"};
    char nameB_[64]{"Fighter B"};
    char targetA_[32]{"torso"};
    char targetB_[32]{"torso"};
    std::vector<std::string> targetIdsA_;
    std::vector<std::string> targetNamesA_;
    std::vector<std::string> targetIdsB_;
    std::vector<std::string> targetNamesB_;
    int targetIndexA_{0};
    int targetIndexB_{0};
    double divineSenseA_{100.0};
    double divineSenseB_{100.0};
    double qiA_{10.0};
    double maxQiA_{10.0};
    double qiB_{10.0};
    double maxQiB_{10.0};
    SplitPaneState combatSplit_;
};

} // namespace terra::ui
