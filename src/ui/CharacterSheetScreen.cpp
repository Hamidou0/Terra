#include "CharacterSheetScreen.h"

#include "systems/DerivedStatsEngine.h"

#include <imgui.h>
#include <algorithm>

namespace terra::ui {
namespace {
void navigation(app::GameSession& session, app::AppScreen& screen) {
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Inventory")) screen = app::AppScreen::Inventory;
    ImGui::SameLine();
    if (ImGui::Button("Cultivation")) screen = app::AppScreen::Cultivation;
    ImGui::SameLine();
    if (ImGui::Button("Sparring")) screen = app::AppScreen::Sparring;
    ImGui::SameLine();
    if (ImGui::Button("World")) screen = app::AppScreen::World;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;

    ImGui::SameLine();
    if (ImGui::Button("Save")) {
        std::string message;
        session.save(message);
        session.setStatus(message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        std::string message;
        session.load(message);
        session.setStatus(message);
    }
    if (!session.status().empty()) ImGui::TextWrapped("%s", session.status().c_str());
}
}

void CharacterSheetScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    const auto& character = session.character();
    const auto& data = session.data();
    const auto derived = session.derived().compute(character);
    const auto* stage = session.cultivation().currentStage(character.cultivation);

    ImGui::SetNextWindowSize(ImVec2(1080, 760), ImGuiCond_FirstUseEver);
    ImGui::Begin("Character Sheet");
    navigation(session, screen);
    ImGui::Separator();

    ImGui::Text("%s", character.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s / %s | %s | Age %d / %d | %s",
        character.raceName.c_str(), character.subraceName.c_str(), character.backgroundName.c_str(),
        character.age, character.maximumLifespan, character.lifeStage.c_str());
    ImGui::Text("Realm: %s", stage ? stage->name.c_str() : character.cultivation.realmId.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| Qi %.2f / %.2f | Recovery %.3f/day", character.cultivation.currentQi,
        character.cultivation.maximumQi, character.cultivation.qiRecoveryPerDay);

    if (ImGui::BeginTabBar("sheet-tabs")) {
        if (ImGui::BeginTabItem("Overview")) {
            ImGui::TextWrapped("%s", character.history.c_str());
            ImGui::Separator();
            ImGui::Text("Derived combat statistics");
            ImGui::Text("Physical HP %.0f | Soul HP %.0f | Body Defense %.1f | Soul Defense %.1f",
                derived.maximumPhysicalHp, derived.maximumSoulHp, derived.bodyDefense, derived.soulDefense);
            ImGui::Text("Attack Speed %.2f | Movement %.2f | Qi Power %.1f | Soul Power %.1f",
                derived.attackSpeed, derived.movementSpeed, derived.qiPower, derived.soulPower);
            ImGui::Text("Physical Stamina %.0f | Qi Recovery / round %.3f | Anatomy efficiency %.2f",
                derived.physicalStamina, derived.qiRecoveryPerRound, derived.anatomyEfficiency);

            ImGui::Separator();
            ImGui::Text("Ancestry");
            if (character.ancestry.summary.empty()) ImGui::TextDisabled("No recorded ancestry.");
            else ImGui::TextWrapped("%s", character.ancestry.summary.c_str());
            if (character.ancestry.parentRoll) {
                ImGui::TextDisabled("Mother: %s (%s) | Father: %s (%s)",
                    character.ancestry.mother.name.c_str(), character.ancestry.mother.subraceName.c_str(),
                    character.ancestry.father.name.c_str(), character.ancestry.father.subraceName.c_str());
                ImGui::TextDisabled("Outlier: %s | Mixed ancestry: %s",
                    core::outlierTierName(character.ancestry.outlierTier),
                    character.ancestry.mixedAncestry ? "yes" : "no");
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Attributes")) {
            if (ImGui::BeginTable("character-attributes", 4,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Attribute");
                ImGui::TableSetupColumn("Value");
                ImGui::TableSetupColumn("Potential");
                ImGui::TableSetupColumn("Experience");
                ImGui::TableHeadersRow();
                for (const auto& definition : data.attributes()) {
                    const auto found = character.attributes.find(definition.id);
                    if (found == character.attributes.end()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(definition.name.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f",
                        core::effectiveAttributeValue(character, definition.id));
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(found->second.potentialGrade.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", found->second.experience);
                }
                ImGui::EndTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Spiritual Root")) {
            ImGui::Text("Grade: %s | Value %.2f | %s", character.spiritualRoot.grade.c_str(),
                character.spiritualRoot.currentValue,
                character.spiritualRoot.neutral ? "Neutral" : "Elementally aligned");
            if (!character.spiritualRoot.elementalLeanings.empty()) {
                ImGui::Text("Leanings:");
                for (const auto& elementId : character.spiritualRoot.elementalLeanings) {
                    ImGui::SameLine();
                    if (const auto* element = data.element(elementId))
                        ImGui::Text("[%s]", element->name.c_str());
                    else
                        ImGui::Text("[%s]", elementId.c_str());
                }
            }
            ImGui::Separator();
            if (ImGui::BeginTable("root-affinities", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Element");
                ImGui::TableSetupColumn("Grade");
                ImGui::TableSetupColumn("Value");
                ImGui::TableSetupColumn("Learning");
                ImGui::TableSetupColumn("Resist / Comp.");
                ImGui::TableHeadersRow();
                for (const auto& element : data.elements()) {
                    const auto found = character.affinities.find(element.id);
                    if (found == character.affinities.end()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(found->second.grade.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", found->second.currentValue);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", found->second.learningSpeed);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f / %.2f",
                        found->second.resistance, found->second.comprehension);
                }
                ImGui::EndTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Anatomy")) {
            if (ImGui::BeginTable("character-anatomy", 5,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Node");
                ImGui::TableSetupColumn("Category");
                ImGui::TableSetupColumn("Weight");
                ImGui::TableSetupColumn("Integrity");
                ImGui::TableSetupColumn("Soul");
                ImGui::TableHeadersRow();
                for (const auto& [id, node] : character.anatomy.nodes) {
                    (void)id;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.category.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", node.weight);
                    ImGui::TableNextColumn(); ImGui::Text("%.0f / %.0f", node.integrity, node.maximumIntegrity);
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.soulNode ? "yes" : "no");
                }
                ImGui::EndTable();
            }
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Society")) {
            if (character.society.memberships.empty()) ImGui::TextDisabled("No organizational membership.");
            for (const auto& membership : character.society.memberships) {
                const auto found = std::find_if(data.organizations().begin(), data.organizations().end(),
                    [&membership](const auto& organization) { return organization.id == membership.organizationId; });
                const std::string name = found == data.organizations().end()
                    ? membership.organizationId : found->name;
                ImGui::Text("%s — rank %s", name.c_str(), membership.rankId.c_str());
                ImGui::TextDisabled("Service %.1f | Reputation %.1f | Contribution %.1f | Loyalty %.1f",
                    membership.service, membership.reputation, membership.contribution, membership.loyalty);
            }
            ImGui::Separator();
            ImGui::Text("Known techniques");
            for (const auto& skillId : character.learnedCombatSkills) {
                const auto* technique = data.technique(skillId);
                ImGui::BulletText("%s", technique ? technique->name.c_str() : skillId.c_str());
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace terra::ui
