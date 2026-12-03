#include "CharacterCreationScreen.h"

#include "systems/CharacterGenerator.h"
#include "systems/CultivationEngine.h"
#include "systems/CombatEngine.h"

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
            ImGui::TableNextColumn(); ImGui::Text("%.1f (base %.1f)", core::effectiveAttributeValue(character, definition.id), state.value);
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
        static core::Combatant player{"Player"};
        static core::Combatant opponent{"Training Dummy", 100, 100, 100, 100, 2, 2, 4, 3, 100, 100, true};
        static std::string combatMessage{"Study a combat manual, then test the skill here."};
        static int selectedReaction = 0;
        static const char* reactions[] = {"Endure", "Evade", "Parry", "Quick Defense"};
        ImGui::Text("You: Physical %.0f | Soul %.0f | Qi %.1f | Stamina %.1f", player.physicalHp, player.soulHp, player.currentQi, player.physicalStamina);
        ImGui::Text("Dummy: Physical %.0f | Soul %.0f", opponent.physicalHp, opponent.soulHp);
        ImGui::Combo("Reaction", &selectedReaction, reactions, 4);
        if (ImGui::Button("Reset sparring")) { player = core::Combatant{"Player"}; opponent = core::Combatant{"Training Dummy", 100, 100, 100, 100, 2, 2, 4, 3, 100, 100, true}; }
        for (const auto& skillId : character.learnedCombatSkills) {
            const auto item = std::find_if(itemRegistry.items().begin(), itemRegistry.items().end(), [&skillId](const auto& pair) { return pair.second.grantedSkillId == skillId; });
            if (item == itemRegistry.items().end()) continue;
            const auto& def = item->second;
            core::CombatSkill skill{skillId, def.name, def.skillRole == "defense",
                def.stats.contains("physicalDamage") ? def.stats.at("physicalDamage") : 0.0,
                def.stats.contains("soulDamage") ? def.stats.at("soulDamage") : 0.0,
                def.stats.contains("physicalDefense") ? def.stats.at("physicalDefense") : 0.0,
                def.stats.contains("soulDefense") ? def.stats.at("soulDefense") : 0.0,
                def.stats.contains("qiCost") ? def.stats.at("qiCost") : 0.0,
                def.stats.contains("staminaCost") ? def.stats.at("staminaCost") : 0.0,
                def.stats.contains("speed") ? def.stats.at("speed") : 1.0};
            skill.defensive = def.skillRole == "defense";
            const std::string button = (skill.defensive ? "Use defense: " : "Use attack: ") + skill.name;
            if (ImGui::Button(button.c_str())) {
                if (skill.defensive) {
                    const auto result = systems::CombatEngine::useDefensiveSkill(player, opponent, skill, 8.0, 3.0);
                    combatMessage = result.message;
                } else {
                    const auto result = systems::CombatEngine::useOffensiveSkill(player, opponent, skill, core::CombatAction::Endure);
                    combatMessage = result.message;
                }
            }
        }
        if (ImGui::Button("Dummy attacks (test selected reaction)")) {
            const auto reaction = selectedReaction == 1 ? core::CombatAction::Evade : selectedReaction == 2 ? core::CombatAction::Parry : selectedReaction == 3 ? core::CombatAction::QuickDefense : core::CombatAction::Endure;
            const auto result = systems::CombatEngine::resolveAttack(opponent, player, reaction, 8.0, 3.0);
            combatMessage = result.message;
        }
        if (!character.learnedCombatSkills.empty()) ImGui::Text("Learned manuals unlock the matching combat actions above.");
        ImGui::TextWrapped("%s", combatMessage.c_str());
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
