#include "CharacterCreationScreen.h"

#include "systems/CharacterGenerator.h"
#include "systems/CultivationEngine.h"
#include "systems/CombatEngine.h"
#include "systems/CombatAIEngine.h"

#include <imgui.h>
#include <algorithm>
#include <string>
#include <vector>

namespace terra::ui {
namespace {
int findIndex(const auto& items, const std::string& id) {
    for (std::size_t i = 0; i < items.size(); ++i) if (items[i].id == id) return static_cast<int>(i);
    return 0;
}
}

bool CharacterCreationScreen::draw(const registry::GameDataRegistry& data, core::Character& character, const registry::ItemRegistry& itemRegistry) {
    static int raceIndex = 0;
    static int subraceIndex = 0;
    static int backgroundIndex = 0;
    static char characterName[96] = "New Cultivator";
    static bool initialized = false;
    if (!initialized && !data.races().empty() && !data.backgrounds().empty()) {
        character.raceId = data.races().front().id;
        character.subraceId = data.races().front().subraces.front().id;
        character.backgroundId = data.backgrounds().front().id;
        raceIndex = 0;
        subraceIndex = 0;
        backgroundIndex = 0;
        initialized = true;
    }

    bool regenerate = character.attributes.empty();
    ImGui::SetNextWindowSize(ImVec2(1020, 720), ImGuiCond_FirstUseEver);
    ImGui::Begin("Character Creation — First Cultivation");
    ImGui::TextWrapped("Choose an origin and background. Your numeric attributes and potential grades are rolled independently.");
    ImGui::Separator();

    std::vector<const char*> raceNames;
    for (const auto& race : data.races()) raceNames.push_back(race.name.c_str());
    if (ImGui::Combo("Race", &raceIndex, raceNames.data(), static_cast<int>(raceNames.size()))) {
        subraceIndex = 0;
        regenerate = true;
    }
    const auto& race = data.races()[static_cast<std::size_t>(raceIndex)];
    std::vector<const char*> subraceNames;
    for (const auto& subrace : race.subraces) subraceNames.push_back(subrace.name.c_str());
    if (ImGui::Combo("Subrace", &subraceIndex, subraceNames.data(), static_cast<int>(subraceNames.size()))) regenerate = true;

    std::vector<const char*> backgroundNames;
    for (const auto& background : data.backgrounds()) backgroundNames.push_back(background.name.c_str());
    if (ImGui::Combo("Background", &backgroundIndex, backgroundNames.data(), static_cast<int>(backgroundNames.size()))) regenerate = true;
    ImGui::InputText("Name", characterName, sizeof(characterName));

    const auto& subrace = race.subraces[static_cast<std::size_t>(subraceIndex)];
    const auto& background = data.backgrounds()[static_cast<std::size_t>(backgroundIndex)];
    if (regenerate) {
        systems::CharacterGenerator generator(data);
        character = generator.generate(race.id, subrace.id, background.id, 3);
    }
    character.name = characterName;

    ImGui::Separator();
    ImGui::Text("%s — %s", race.name.c_str(), subrace.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("Background: %s", background.name.c_str());
    ImGui::TextDisabled("Potential grades and numeric values are separate. C is the typical human potential grade.");

    if (ImGui::BeginTable("attribute-table", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Core Attribute");
        ImGui::TableSetupColumn("Numeric Value");
        ImGui::TableSetupColumn("Potential");
        ImGui::TableSetupColumn("Background Bonus");
        ImGui::TableHeadersRow();
        for (const auto& definition : data.attributes()) {
            const auto& state = character.attributes.at(definition.id);
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(state.name.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%.1f", core::effectiveAttributeValue(character, definition.id));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(state.potentialGrade.c_str());
            ImGui::TableNextColumn();
            const auto bonus = background.attributeBonuses.find(definition.id);
            if (bonus != background.attributeBonuses.end()) ImGui::Text("+%.1f", bonus->second);
            else ImGui::TextDisabled("—");
        }
        ImGui::EndTable();
    }

    ImGui::Separator();
    ImGui::Text("Spiritual Root: %s grade | %.1f", character.spiritualRoot.grade.c_str(), character.spiritualRoot.currentValue);
    if (character.spiritualRoot.neutral) ImGui::Text("Composition: Neutral");
    else {
        ImGui::Text("Elemental leanings:");
        for (const auto& elementId : character.spiritualRoot.elementalLeanings) {
            const auto found = std::find_if(data.elements().begin(), data.elements().end(), [&elementId](const auto& item) { return item.id == elementId; });
            if (found != data.elements().end()) { ImGui::SameLine(); ImGui::TextUnformatted(found->name.c_str()); }
        }
    }

    if (ImGui::CollapsingHeader("Elemental affinities")) {
        if (ImGui::BeginTable("affinity-table", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Element"); ImGui::TableSetupColumn("Grade"); ImGui::TableSetupColumn("Current value"); ImGui::TableHeadersRow();
            for (const auto& element : data.elements()) {
                const auto& affinity = character.affinities.at(element.id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(affinity.grade.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", affinity.currentValue);
            }
            ImGui::EndTable();
        }
    }

    ImGui::Separator();
    static std::string cultivationMessage{"Realm progression loaded from data/realms.json."};
    const auto* currentRealmStage = systems::CultivationEngine::currentStage(character.cultivation, data.realms());
    std::string realmName = character.cultivation.realmId;
    const auto currentRealm = std::find_if(data.realms().begin(), data.realms().end(), [&character](const auto& realmDef) {
        return realmDef.id == character.cultivation.realmId;
    });
    if (currentRealm != data.realms().end()) realmName = currentRealm->name;
    ImGui::Text("Cultivation: %s | %s", realmName.c_str(), currentRealmStage ? currentRealmStage->name.c_str() : "Unknown stage");
    ImGui::Text("Current / Maximum Qi: %.3f / %.3f", character.cultivation.currentQi, character.cultivation.maximumQi);
    if (const auto* next = systems::CultivationEngine::nextStage(character.cultivation, data.realms())) {
        ImGui::Text("Next threshold: %.1f max Qi | Cost: %.1f current Qi", next->qiThreshold, next->breakthroughQiCost);
    } else {
        ImGui::TextDisabled("Final configured realm stage");
    }
    if (!cultivationMessage.empty()) ImGui::TextWrapped("%s", cultivationMessage.c_str());
    if (ImGui::Button("Meditate for one day")) {
        const auto result = systems::CultivationEngine::meditate(character, character.cultivation, 24.0, 1.0);
        cultivationMessage = result.message;
    }
    ImGui::SameLine();
    if (ImGui::Button("Wait one day")) {
        const double recovered = systems::CultivationEngine::restoreQi(character, 24.0, false);
        cultivationMessage = "Passive Qi recovery: +" + std::to_string(recovered);
    }
    ImGui::SameLine();
    if (ImGui::Button("Attempt breakthrough")) {
        const auto result = systems::CultivationEngine::attemptBreakthrough(character, character.cultivation, data.realms());
        cultivationMessage = result.message;
        if (result.success) {
            cultivationMessage += " Max Qi +" + std::to_string(result.maximumQiGained) + ". Attribute gains: base plus active-method share.";
        }
    }
    if (ImGui::CollapsingHeader("Inventory and item bank")) {
        ImGui::Text("Carried weight: %.1f / %.1f", character.inventory.weight(itemRegistry.items()), character.inventory.maximumWeight);
        if (ImGui::BeginTable("item-bank", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Item"); ImGui::TableSetupColumn("Category"); ImGui::TableSetupColumn("Weight"); ImGui::TableSetupColumn("Pack"); ImGui::TableHeadersRow();
            for (const auto& [id, item] : itemRegistry.items()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(item.name.c_str());
                ImGui::TableNextColumn(); ImGui::TextUnformatted(item.category.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", item.weight);
                ImGui::TableNextColumn();
                const std::string buttonId = "Add##" + id;
                if (ImGui::SmallButton(buttonId.c_str())) character.inventory.add(item, 1);
                if (item.category == "combat_skill") {
                    ImGui::SameLine();
                    const bool owned = std::any_of(character.inventory.stacks.begin(), character.inventory.stacks.end(), [&id](const auto& stack) { return stack.itemId == id && stack.quantity > 0; });
                    const bool learned = std::find(character.learnedCombatSkills.begin(), character.learnedCombatSkills.end(), item.grantedSkillId) != character.learnedCombatSkills.end();
                    ImGui::BeginDisabled(!owned || learned || item.grantedSkillId.empty());
                    const std::string studyId = "Study##" + id;
                    if (ImGui::SmallButton(studyId.c_str())) character.learnedCombatSkills.push_back(item.grantedSkillId);
                    ImGui::EndDisabled();
                }
            }
            ImGui::EndTable();
        }
        if (ImGui::BeginTable("inventory", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("Carried Item"); ImGui::TableSetupColumn("Count"); ImGui::TableSetupColumn("Remove"); ImGui::TableHeadersRow();
            for (const auto& stack : character.inventory.stacks) {
                const auto found = itemRegistry.items().find(stack.itemId);
                if (found == itemRegistry.items().end()) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(found->second.name.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%d", stack.quantity);
                ImGui::TableNextColumn();
                const std::string buttonId = "Remove##" + stack.itemId;
                if (ImGui::SmallButton(buttonId.c_str())) character.inventory.remove(stack.itemId, 1, found->second.weight);
            }
            ImGui::EndTable();
        }
    }

    if (ImGui::CollapsingHeader("Combat sparring")) {
        static core::Combatant opponent{"Training Dummy"};
        static double opponentCurrentQi{100.0};
        static constexpr double opponentMaximumQi = 100.0;
        static bool awaitingReaction = false;
        static double incomingPhysical = 0.0;
        static double incomingSoul = 0.0;
        static core::CombatSkill pendingAttackSkill{};
        static core::CombatSkill pendingOpponentSkill{};
        static bool pendingAttackIsSkill = false;
        static std::string combatMessage{"Phase 1: both fighters choose to attack."};
        static std::string phase2Feedback;
        static bool phase2Failed = false;
        static std::string playerRoundReport{"Player: no exchange yet."};
        static std::string dummyRoundReport{"Dummy: no exchange yet."};
        static bool combatEnded = false;
        static bool editCombatAttributes = false;
        static int selectedReaction = 0;
        static const char* reactions[] = {"Attack Through", "Endure", "Evade", "Parry", "Quick Defense"};
        static int selectedQuickDefense = 0;
        static int selectedAnatomy = 1;
        static const char* anatomyParts[] = {"Head", "Torso", "Arm", "Leg"};
        static core::Combatant player{"Player"};
        player.sharedCurrentQi = &character.cultivation.currentQi;
        opponent.sharedCurrentQi = &opponentCurrentQi;
        player.qiRecoveryPerRound = systems::CultivationEngine::calculateQiRecoveryPerDay(character) * 24.0;
        player.speed = core::effectiveAttributeValue(character, "dexterity");
        player.dexterity = player.speed;
        player.strength = core::effectiveAttributeValue(character, "strength");
        if (std::find(character.learnedCombatSkills.begin(), character.learnedCombatSkills.end(), "basic_offense") == character.learnedCombatSkills.end()) character.learnedCombatSkills.push_back("basic_offense");
        if (std::find(character.learnedCombatSkills.begin(), character.learnedCombatSkills.end(), "basic_defensive") == character.learnedCombatSkills.end()) character.learnedCombatSkills.push_back("basic_defensive");
        if (player.anatomyHealth.empty()) player.anatomyHealth = {{"head",100},{"torso",100},{"arm",100},{"leg",100}};
        if (opponent.anatomyHealth.empty()) opponent.anatomyHealth = {{"head",100},{"torso",100},{"arm",100},{"leg",100}};
        auto getLearnedSkill = [&](const std::string& skillId) {
            if (skillId == "basic_offense") return core::CombatSkill{"basic_offense", "Basic Offense", false, 2, 0, 0, 0, 0.001, 0, 1};
            if (skillId == "basic_defensive") return core::CombatSkill{"basic_defensive", "Basic Defensive", true, 0, 0, 2, 2, 0.001, 0, 1};
            const auto found = std::find_if(itemRegistry.items().begin(), itemRegistry.items().end(), [&](const auto& pair) { return pair.second.grantedSkillId == skillId; });
            if (found == itemRegistry.items().end()) return core::CombatSkill{};
            const auto& definition = found->second;
            return core::CombatSkill{skillId, definition.name, definition.skillRole == "defense",
                definition.stats.contains("physicalDamage") ? definition.stats.at("physicalDamage") : 0.0,
                definition.stats.contains("soulDamage") ? definition.stats.at("soulDamage") : 0.0,
                definition.stats.contains("physicalDefense") ? definition.stats.at("physicalDefense") : 0.0,
                definition.stats.contains("soulDefense") ? definition.stats.at("soulDefense") : 0.0,
                definition.stats.contains("qiCost") ? definition.stats.at("qiCost") : 0.0,
                definition.stats.contains("staminaCost") ? definition.stats.at("staminaCost") : 0.0,
                definition.stats.contains("speed") ? definition.stats.at("speed") : 1.0};
        };
        std::vector<core::CombatSkill> opponentSkills{
            {"basic_offense", "Basic Offense", false, 2, 0, 0, 0, 0.001, 0, 1},
            {"basic_defensive", "Basic Defensive", true, 0, 0, 2, 2, 0.001, 0, 1}
        };
        for (const auto& [itemId, definition] : itemRegistry.items()) {
            (void)itemId;
            if (definition.category != "combat_skill" || definition.grantedSkillId.empty()) continue;
            opponentSkills.push_back(getLearnedSkill(definition.grantedSkillId));
        }
        const auto chooseOpponentAction = [&]() {
            return systems::CombatAIEngine::chooseAction(opponentSkills, opponent.aiTier,
                opponentCurrentQi, opponent.physicalStamina);
        };
        auto resolveAttackAction = [&](const core::CombatSkill* selectedSkill) {
            const bool isSkill = selectedSkill != nullptr;
            const core::CombatSkill playerAction = isSkill ? *selectedSkill : core::CombatSkill{"basic_attack", "Basic Attack", false, 2, 0, 0, 0, 0, 0, 1};
            const double qiCost = isSkill ? selectedSkill->qiCost : 0.0;
            const double staminaCost = isSkill ? selectedSkill->staminaCost : 0.0;
            if ((isSkill && selectedSkill->defensive) || character.cultivation.currentQi < qiCost || player.physicalStamina < staminaCost) {
                combatMessage = "Attack unavailable: wrong skill type or insufficient Qi/stamina.";
                return;
            }
            player.targetAnatomy = selectedAnatomy == 0 ? "head" : selectedAnatomy == 2 ? "arm" : selectedAnatomy == 3 ? "leg" : "torso";
            phase2Feedback.clear();
            const auto opponentChoice = chooseOpponentAction();
            if (!opponentChoice.valid) { combatMessage = "The opponent has no affordable combat skill."; return; }
            const auto& enemyAction = opponentChoice.skill;
            if (enemyAction.defensive) {
                const auto result = systems::CombatEngine::resolveAttackAgainstDefense(player, opponent, playerAction, enemyAction);
                combatMessage = result.message;
                playerRoundReport = "Player dealt " + std::to_string(result.physicalDamage) + " physical and " + std::to_string(result.soulDamage) + " soul damage; took 0 damage.";
                dummyRoundReport = "Dummy defended with " + enemyAction.name + "; took " + std::to_string(result.physicalDamage) + " physical and " + std::to_string(result.soulDamage) + " soul damage.";
                combatEnded = result.combatEnded;
                if (player.alive && opponent.alive) {
                    const double playerRecovered = systems::CombatEngine::restoreQiAfterRound(player, character.cultivation.maximumQi);
                    const double opponentRecovered = systems::CombatEngine::restoreQiAfterRound(opponent, opponentMaximumQi);
                    combatMessage += " Round Qi recovery: player +" + std::to_string(playerRecovered) + ", dummy +" + std::to_string(opponentRecovered) + ".";
                }
                return;
            }
            const double actionSpeed = playerAction.speed;
            const double playerAttackSpeed = player.speed + player.momentum + actionSpeed;
            const double dummyAttackSpeed = opponent.speed + opponent.momentum + enemyAction.speed;
            if (playerAttackSpeed < dummyAttackSpeed) {
                incomingPhysical = enemyAction.physicalDamage;
                incomingSoul = enemyAction.soulDamage;
                pendingAttackIsSkill = isSkill;
                if (isSkill) pendingAttackSkill = *selectedSkill;
                pendingOpponentSkill = enemyAction;
                awaitingReaction = true;
                phase2Feedback.clear();
                combatMessage = "The dummy's faster attack is incoming. Phase 2: choose your reaction, then your attack resolves.";
                return;
            }
            auto fastStrike = isSkill
                ? systems::CombatEngine::useOffensiveSkill(player, opponent, *selectedSkill, core::CombatAction::Attack)
                : systems::CombatEngine::performBasicAttack(player, opponent);
            if (fastStrike.message.find("unavailable") != std::string::npos) { combatMessage = fastStrike.message; return; }
            playerRoundReport = "Player dealt " + std::to_string(fastStrike.physicalDamage) + " physical and " + std::to_string(fastStrike.soulDamage) + " soul damage; took ";
            dummyRoundReport = "Dummy took " + std::to_string(fastStrike.physicalDamage) + " physical and " + std::to_string(fastStrike.soulDamage) + " soul damage; dealt ";
            if (!fastStrike.combatEnded && opponent.alive) {
                auto faster = player;
                auto slower = opponent;
                faster.speed += actionSpeed;
                slower.speed += enemyAction.speed;
                const double slowScale = systems::CombatEngine::slowerAttackDamageScale(faster, slower);
                if (slowScale == 0.0) {
                    opponent.staggeredTurns = 1;
                    playerRoundReport += "0 damage; dummy staggered before its strike.";
                    dummyRoundReport += "0 damage; its strike was interrupted.";
                } else {
                    const auto slowStrike = systems::CombatEngine::useOffensiveSkill(opponent, player, enemyAction, core::CombatAction::Attack, slowScale);
                    playerRoundReport += std::to_string(slowStrike.physicalDamage) + " physical and " + std::to_string(slowStrike.soulDamage) + " soul damage.";
                    dummyRoundReport += std::to_string(slowStrike.physicalDamage) + " physical and " + std::to_string(slowStrike.soulDamage) + " soul damage.";
                }
            } else {
                playerRoundReport += "0 damage.";
                dummyRoundReport += "0 damage; defeated before its attack.";
            }
            combatMessage = "Both selected attacks. Faster action resolved first.";
            combatEnded = fastStrike.combatEnded || !player.alive || !opponent.alive;
            if (player.alive && opponent.alive) {
                const double playerRecovered = systems::CombatEngine::restoreQiAfterRound(player, character.cultivation.maximumQi);
                const double opponentRecovered = systems::CombatEngine::restoreQiAfterRound(opponent, opponentMaximumQi);
                combatMessage += " Round Qi recovery: player +" + std::to_string(playerRecovered) + ", dummy +" + std::to_string(opponentRecovered) + ".";
            }
        };
        ImGui::Text("You: Physical %.0f | Soul %.0f | Qi %.2f / %.2f | Stamina %.1f", player.physicalHp, player.soulHp,
            character.cultivation.currentQi, character.cultivation.maximumQi, player.physicalStamina);
        ImGui::Text("Dummy: Physical %.0f | Soul %.0f", opponent.physicalHp, opponent.soulHp);
        if (ImGui::Checkbox("Edit combat attributes", &editCombatAttributes)) {
            player.strength = core::effectiveAttributeValue(character, "strength");
            player.dexterity = core::effectiveAttributeValue(character, "dexterity");
            player.speed = player.dexterity;
        }
        if (editCombatAttributes) {
            const auto editDouble = [](const char* label, double& value, double minimum, double maximum, float speed) {
                ImGui::DragScalar(label, ImGuiDataType_Double, &value, speed, &minimum, &maximum, "%.1f");
            };
            if (ImGui::TreeNode("Player attributes")) {
                for (const auto& definition : data.attributes()) {
                    const auto attribute = character.attributes.find(definition.id);
                    if (attribute == character.attributes.end()) continue;
                    const std::string label = definition.name + "##player_" + definition.id;
                    editDouble(label.c_str(), attribute->second.value, 0.0, 10000.0, 0.1f);
                }
                editDouble("Body Defense##player", player.bodyDefense, 0.0, 10000.0, 0.1f);
                editDouble("Soul Defense##player", player.soulDefense, 0.0, 10000.0, 0.1f);
                ImGui::TreePop();
            }
            if (ImGui::TreeNode("Training dummy attributes")) {
                editDouble("Strength##dummy", opponent.strength, 0.0, 10000.0, 0.1f);
                editDouble("Dexterity##dummy", opponent.dexterity, 0.0, 10000.0, 0.1f);
                editDouble("Speed##dummy", opponent.speed, 0.0, 10000.0, 0.1f);
                editDouble("Body Defense##dummy", opponent.bodyDefense, 0.0, 10000.0, 0.1f);
                editDouble("Soul Defense##dummy", opponent.soulDefense, 0.0, 10000.0, 0.1f);
                ImGui::TreePop();
            }
            player.strength = core::effectiveAttributeValue(character, "strength");
            player.dexterity = core::effectiveAttributeValue(character, "dexterity");
            player.speed = player.dexterity;
        }
        if (!awaitingReaction && !combatEnded) {
            ImGui::Combo("Target anatomy", &selectedAnatomy, anatomyParts, 4);
            if (ImGui::Button("Basic attack (no Qi)")) {
                resolveAttackAction(nullptr);
            }
            ImGui::SameLine();
            if (ImGui::Button("Flee")) {
                const auto result = systems::CombatEngine::attemptFlee(player, opponent, false);
                playerRoundReport = "Player took " + std::to_string(result.physicalDamage) + " critical physical damage while fleeing.";
                dummyRoundReport = "Dummy dealt " + std::to_string(result.physicalDamage) + " critical physical damage.";
                combatMessage = result.message;
                combatEnded = result.playerEscaped || !player.alive;
            }
            ImGui::TextWrapped("Basic Defense is a learned technique used through Quick Defense. Evade and Parry are reactions.");
        } else {
            ImGui::Text("Phase 2: respond to the faster attack (physical %.1f, soul %.1f). Attack Through is the only option that launches your slower strike.", incomingPhysical, incomingSoul);
            ImGui::Combo("Phase 2 action", &selectedReaction, reactions, 5);
            std::vector<std::pair<std::string, core::CombatSkill>> quickDefenses;
            for (const auto& skillId : character.learnedCombatSkills) {
                const auto item = std::find_if(itemRegistry.items().begin(), itemRegistry.items().end(), [&skillId](const auto& pair) { return pair.second.grantedSkillId == skillId; });
                if (item == itemRegistry.items().end() && skillId != "basic_defensive") continue;
                const auto& def = item == itemRegistry.items().end() ? core::ItemDefinition{} : item->second;
                if (skillId != "basic_defensive" && def.skillRole != "defense") continue;
                core::CombatSkill skill;
                if (skillId == "basic_defensive") skill = {"basic_defensive", "Basic Defensive", true, 0, 0, 2, 2, 0.001, 0, 1};
                else skill = {skillId, def.name, true,
                    def.stats.contains("physicalDamage") ? def.stats.at("physicalDamage") : 0.0,
                    def.stats.contains("soulDamage") ? def.stats.at("soulDamage") : 0.0,
                    def.stats.contains("physicalDefense") ? def.stats.at("physicalDefense") : 0.0,
                    def.stats.contains("soulDefense") ? def.stats.at("soulDefense") : 0.0,
                    def.stats.contains("qiCost") ? def.stats.at("qiCost") : 0.0,
                    def.stats.contains("staminaCost") ? def.stats.at("staminaCost") : 0.0,
                    def.stats.contains("speed") ? def.stats.at("speed") : 1.0};
                quickDefenses.emplace_back(skill.name, skill);
            }
            if (selectedReaction == 4 && !quickDefenses.empty()) {
                std::vector<const char*> defenseNames;
                for (const auto& entry : quickDefenses) defenseNames.push_back(entry.first.c_str());
                selectedQuickDefense = std::clamp(selectedQuickDefense, 0, static_cast<int>(defenseNames.size()) - 1);
                ImGui::Combo("Defensive technique", &selectedQuickDefense, defenseNames.data(), static_cast<int>(defenseNames.size()));
            }
            if (ImGui::Button("Flee from Phase 2")) {
                const auto result = systems::CombatEngine::attemptFlee(player, opponent, true);
                playerRoundReport = "Player took " + std::to_string(result.physicalDamage) + " critical physical damage while fleeing.";
                dummyRoundReport = "Dummy dealt " + std::to_string(result.physicalDamage) + " critical physical damage.";
                combatMessage = result.message;
                awaitingReaction = false;
                pendingAttackIsSkill = false;
                combatEnded = result.playerEscaped || result.combatEnded || !player.alive;
            }
            ImGui::SameLine();
            if (ImGui::Button("Resolve reaction")) {
                const auto result = selectedReaction == 0
                    ? systems::CombatEngine::useOffensiveSkill(opponent, player, pendingOpponentSkill, core::CombatAction::Attack)
                    : selectedReaction == 4
                    ? (quickDefenses.empty() ? core::CombatResult{"No learned defensive skill is available.", 0, 0, false, false} :
                        systems::CombatEngine::useQuickDefense(player, opponent, quickDefenses[static_cast<std::size_t>(selectedQuickDefense)].second, incomingPhysical, incomingSoul))
                    : systems::CombatEngine::reactToAttack(player, opponent,
                        selectedReaction == 2 ? core::CombatAction::Evade : selectedReaction == 3 ? core::CombatAction::Parry : core::CombatAction::Endure,
                        incomingPhysical, incomingSoul);
                if (selectedReaction != 0) {
                    opponentCurrentQi = std::max(0.0, opponentCurrentQi - pendingOpponentSkill.qiCost);
                    opponent.physicalStamina = std::max(0.0, opponent.physicalStamina - pendingOpponentSkill.staminaCost);
                }
                playerRoundReport = "Player took " + std::to_string(result.physicalDamage) + " physical and " + std::to_string(result.soulDamage) + " soul damage.";
                dummyRoundReport = "Dummy used " + pendingOpponentSkill.name + "; took 0 damage from the reaction; ";
                combatMessage = result.message;
                if (selectedReaction >= 2) {
                    const char* actionName = selectedReaction == 2 ? "Evade" : selectedReaction == 3 ? "Parry" : "Quick Defense";
                    phase2Failed = result.message.find("failed") != std::string::npos ||
                                   result.message.find("unavailable") != std::string::npos ||
                                   result.message.find("No learned") != std::string::npos;
                    phase2Feedback = std::string(phase2Failed ? "FAILED — " : "SUCCEEDED — ") + actionName + ": " + result.message;
                } else {
                    phase2Feedback.clear();
                }
                awaitingReaction = false;
                if (selectedReaction == 0 && player.alive && opponent.alive) {
                    auto faster = opponent;
                    auto slower = player;
                    faster.speed += pendingOpponentSkill.speed;
                    slower.speed += pendingAttackIsSkill ? pendingAttackSkill.speed : 1.0;
                    const double slowScale = systems::CombatEngine::slowerAttackDamageScale(faster, slower);
                    if (slowScale == 0.0) {
                        player.staggeredTurns = 1;
                        dummyRoundReport += "0 damage; player staggered before the slower strike.";
                        playerRoundReport += " Player's attack was interrupted by stagger.";
                    } else {
                        const auto slowStrike = pendingAttackIsSkill
                            ? systems::CombatEngine::useOffensiveSkill(player, opponent, pendingAttackSkill, core::CombatAction::Attack, slowScale)
                            : systems::CombatEngine::performBasicAttack(player, opponent, slowScale);
                        dummyRoundReport += std::to_string(slowStrike.physicalDamage) + " physical and " + std::to_string(slowStrike.soulDamage) + " soul damage from the slower attack.";
                        playerRoundReport += " Attack Through dealt " + std::to_string(slowStrike.physicalDamage) + " physical damage.";
                        combatEnded = slowStrike.combatEnded;
                    }
                } else if (selectedReaction != 0) {
                    dummyRoundReport += "0 damage; the player chose a defensive response instead of counterattacking.";
                }
                if (result.combatEnded || !player.alive || !opponent.alive) {
                    combatEnded = true;
                    dummyRoundReport += " 0 counterattack damage.";
                }
                pendingAttackIsSkill = false;
                if (player.alive && opponent.alive) {
                    const double playerRecovered = systems::CombatEngine::restoreQiAfterRound(player, character.cultivation.maximumQi);
                    const double opponentRecovered = systems::CombatEngine::restoreQiAfterRound(opponent, opponentMaximumQi);
                    combatMessage += " Round Qi recovery: player +" + std::to_string(playerRecovered) + ", dummy +" + std::to_string(opponentRecovered) + ".";
                } else {
                    combatEnded = true;
                }
            }
        }
        if (ImGui::Button("Reset sparring")) {
            player = core::Combatant{"Player"};
            opponent = core::Combatant{"Training Dummy"};
            opponentCurrentQi = opponentMaximumQi;
            awaitingReaction = false;
            pendingAttackIsSkill = false;
            incomingPhysical = incomingSoul = 0.0;
            combatEnded = false;
            playerRoundReport = "Player: no exchange yet.";
            dummyRoundReport = "Dummy: no exchange yet.";
            combatMessage = "Sparring reset.";
        }
        ImGui::BeginDisabled(awaitingReaction || !opponent.alive || !player.alive || combatEnded);
        for (const auto& skillId : character.learnedCombatSkills) {
            const auto skill = getLearnedSkill(skillId);
            if (skill.id.empty()) continue;
            const std::string button = std::string(skill.defensive ? "Use defense: " : "Use attack: ") + skill.name;
            if (ImGui::Button(button.c_str())) {
                if (!skill.defensive) {
                    resolveAttackAction(&skill);
                } else {
                    const auto opponentChoice = chooseOpponentAction();
                    if (!opponentChoice.valid) {
                        combatMessage = "The opponent has no affordable combat skill.";
                        continue;
                    }
                    if (opponentChoice.skill.defensive) {
                        if (character.cultivation.currentQi < skill.qiCost || player.physicalStamina < skill.staminaCost ||
                            opponentCurrentQi < opponentChoice.skill.qiCost || opponent.physicalStamina < opponentChoice.skill.staminaCost) {
                            combatMessage = "Defense unavailable: insufficient Qi or stamina.";
                            continue;
                        }
                        character.cultivation.currentQi -= skill.qiCost;
                        player.physicalStamina -= skill.staminaCost;
                        opponentCurrentQi -= opponentChoice.skill.qiCost;
                        opponent.physicalStamina -= opponentChoice.skill.staminaCost;
                        playerRoundReport = "Player defended with " + skill.name + "; took 0 damage.";
                        dummyRoundReport = "Dummy defended with " + opponentChoice.skill.name + "; took 0 damage.";
                        combatMessage = "Both fighters defended; their actions consume normal Qi and stamina costs.";
                        if (!combatEnded) {
                            const double playerRecovered = systems::CombatEngine::restoreQiAfterRound(player, character.cultivation.maximumQi);
                            const double opponentRecovered = systems::CombatEngine::restoreQiAfterRound(opponent, opponentMaximumQi);
                            combatMessage += " Recovery: player +" + std::to_string(playerRecovered) + ", dummy +" + std::to_string(opponentRecovered) + ".";
                        }
                    } else {
                        opponentCurrentQi = std::max(0.0, opponentCurrentQi - opponentChoice.skill.qiCost);
                        opponent.physicalStamina = std::max(0.0, opponent.physicalStamina - opponentChoice.skill.staminaCost);
                        const auto result = systems::CombatEngine::useDefensiveSkill(player, opponent, skill,
                            opponentChoice.skill.physicalDamage, opponentChoice.skill.soulDamage);
                        if (result.message.find("unavailable") == std::string::npos) {
                            playerRoundReport = "Player took " + std::to_string(result.physicalDamage) + " physical and " + std::to_string(result.soulDamage) + " soul damage using " + skill.name + ".";
                            dummyRoundReport = "Dummy attacked with " + opponentChoice.skill.name + "; dealt " + std::to_string(result.physicalDamage) + " physical and " + std::to_string(result.soulDamage) + " soul damage.";
                            combatMessage = result.message;
                            combatEnded = result.combatEnded || !player.alive;
                            if (!combatEnded) {
                                const double playerRecovered = systems::CombatEngine::restoreQiAfterRound(player, character.cultivation.maximumQi);
                                const double opponentRecovered = systems::CombatEngine::restoreQiAfterRound(opponent, opponentMaximumQi);
                                combatMessage += " Recovery: player +" + std::to_string(playerRecovered) + ", dummy +" + std::to_string(opponentRecovered) + ".";
                            }
                        } else {
                            combatMessage = result.message;
                        }
                    }
                }
            }
        }
        ImGui::EndDisabled();
        if (!character.learnedCombatSkills.empty()) ImGui::Text("Learned manuals unlock the matching combat actions above.");
        ImGui::TextWrapped("%s", combatMessage.c_str());
        if (!phase2Feedback.empty()) {
            const ImVec4 color = phase2Failed ? ImVec4(1.0f, 0.35f, 0.3f, 1.0f) : ImVec4(0.35f, 1.0f, 0.45f, 1.0f);
            ImGui::TextColored(color, "%s", phase2Feedback.c_str());
        }
        ImGui::TextWrapped("%s", playerRoundReport.c_str());
        ImGui::TextWrapped("%s", dummyRoundReport.c_str());
    }

    if (character.rerollsRemaining > 0) {
        ImGui::Text("Rerolls remaining: %d", character.rerollsRemaining);
        if (ImGui::Button("Reroll attributes and affinities")) {
            systems::CharacterGenerator generator(data);
            character = generator.generate(race.id, subrace.id, background.id, character.rerollsRemaining - 1);
            character.name = characterName;
        }
    } else {
        ImGui::TextDisabled("No rerolls remaining");
    }
    ImGui::SameLine();
    if (ImGui::Button("Begin Journey")) ImGui::OpenPopup("Prototype milestone");
    if (ImGui::BeginPopupModal("Prototype milestone", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Character creation is the first playable slice. World entry and character saving are planned next.");
        if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
    return true;
}

} // namespace terra::ui
