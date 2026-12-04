#include "CharacterCreationScreen.h"

#include "systems/AncestryEngine.h"

#include <imgui.h>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace terra::ui {
namespace {
const char* gradeColor(const std::string& grade) {
    if (grade == "S") return "#E8C766";
    if (grade == "A") return "#C9A7FF";
    if (grade == "B") return "#7FC8F0";
    if (grade == "C") return "#D7D2C4";
    return "#8D8A82";
}
}

void CharacterCreationScreen::ensureInitialized(app::GameSession& session) {
    if (initialized_) return;
    initialized_ = true;
    const auto& races = session.data().races();
    if (!races.empty()) {
        raceIndex_ = 0;
        subraceIndex_ = 0;
        motherRaceIndex_ = 0;
        motherSubraceIndex_ = 0;
        fatherRaceIndex_ = races.size() > 1 ? 1 : 0;
        fatherSubraceIndex_ = 0;
    }
    backgroundIndex_ = 0;
    templateIndex_ = 0;
    regenerate(session, false);
}

int CharacterCreationScreen::rerollsRemaining() const {
    return draft_.attributes.empty() ? 3 : draft_.rerollsRemaining;
}

void CharacterCreationScreen::rollParents(app::GameSession& session) {
    const auto& races = session.data().races();
    if (races.empty()) return;
    motherRaceIndex_ = std::clamp(motherRaceIndex_, 0, static_cast<int>(races.size()) - 1);
    fatherRaceIndex_ = std::clamp(fatherRaceIndex_, 0, static_cast<int>(races.size()) - 1);
    const auto& motherRace = races[static_cast<std::size_t>(motherRaceIndex_)];
    const auto& fatherRace = races[static_cast<std::size_t>(fatherRaceIndex_)];
    motherSubraceIndex_ = std::clamp(motherSubraceIndex_, 0, static_cast<int>(motherRace.subraces.size()) - 1);
    fatherSubraceIndex_ = std::clamp(fatherSubraceIndex_, 0, static_cast<int>(fatherRace.subraces.size()) - 1);
    const auto& motherSubrace = motherRace.subraces[static_cast<std::size_t>(motherSubraceIndex_)];
    const auto& fatherSubrace = fatherRace.subraces[static_cast<std::size_t>(fatherSubraceIndex_)];
    try {
        auto generator = session.generator();
        mother_ = generator.makeParent("Mother", motherRace.id, motherSubrace.id);
        father_ = generator.makeParent("Father", fatherRace.id, fatherSubrace.id);
        systems::AncestryEngine ancestry(session.data(), session.balance());
        if (!ancestry.canPair(motherRace.id, fatherRace.id)) {
            message_ = "These lineages cannot produce a child. Choose a compatible pairing.";
        }
    } catch (const std::exception& exception) {
        message_ = exception.what();
    }
}

void CharacterCreationScreen::regenerate(app::GameSession& session, bool consumeReroll) {
    const auto& races = session.data().races();
    if (races.empty()) return;
    const auto& backgrounds = session.data().backgrounds();
    if (backgrounds.empty()) return;
    raceIndex_ = std::clamp(raceIndex_, 0, static_cast<int>(races.size()) - 1);
    const auto& race = races[static_cast<std::size_t>(raceIndex_)];
    subraceIndex_ = std::clamp(subraceIndex_, 0, static_cast<int>(race.subraces.size()) - 1);
    backgroundIndex_ = std::clamp(backgroundIndex_, 0, static_cast<int>(backgrounds.size()) - 1);
    const auto& subrace = race.subraces[static_cast<std::size_t>(subraceIndex_)];
    const auto& background = backgrounds[static_cast<std::size_t>(backgroundIndex_)];

    int rerolls = draft_.attributes.empty() ? session.balance().character.rerollLimit
                                            : draft_.rerollsRemaining;
    if (consumeReroll) rerolls = std::max(0, rerolls - 1);

    try {
        auto generator = session.generator();
        draft_ = useParents_
            ? generator.generateFromParents(mother_, father_, background.id, rerolls)
            : generator.generate(race.id, subrace.id, background.id, rerolls);
        draft_.name = name_;
        message_ = "Rolled a new profile.";
    } catch (const std::exception& exception) {
        message_ = std::string("Generation failed: ") + exception.what();
    }
}

void CharacterCreationScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    ensureInitialized(session);
    const auto& data = session.data();
    const auto& races = data.races();
    const auto& backgrounds = data.backgrounds();
    const auto& templates = data.worldTemplates();
    if (races.empty() || backgrounds.empty()) {
        ImGui::TextWrapped("No character definitions are loaded.");
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(1080, 760), ImGuiCond_FirstUseEver);
    ImGui::Begin("Character Creation — First Cultivation");
    ImGui::TextWrapped("Choose an origin and background. Numeric attributes and potential grades are rolled separately; "
                       "lineage can pass grades, ranges, anatomy, senses, and rare outliers.");
    ImGui::Separator();

    bool regenerateRequested = false;
    if (!templates.empty()) {
        std::vector<const char*> templateNames;
        for (const auto& worldTemplate : templates) templateNames.push_back(worldTemplate.name.c_str());
        templateIndex_ = std::clamp(templateIndex_, 0, static_cast<int>(templateNames.size()) - 1);
        if (ImGui::Combo("World template", &templateIndex_, templateNames.data(),
                         static_cast<int>(templateNames.size()))) regenerateRequested = false;
    }

    if (ImGui::Checkbox("Use parent lineage", &useParents_)) {
        if (useParents_) rollParents(session);
        regenerateRequested = true;
    }

    if (!useParents_) {
        std::vector<const char*> raceNames;
        for (const auto& race : races) raceNames.push_back(race.name.c_str());
        raceIndex_ = std::clamp(raceIndex_, 0, static_cast<int>(raceNames.size()) - 1);
        if (ImGui::Combo("Race", &raceIndex_, raceNames.data(), static_cast<int>(raceNames.size()))) {
            subraceIndex_ = 0;
            regenerateRequested = true;
        }
        const auto& race = races[static_cast<std::size_t>(raceIndex_)];
        std::vector<const char*> subraceNames;
        for (const auto& subrace : race.subraces) subraceNames.push_back(subrace.name.c_str());
        subraceIndex_ = std::clamp(subraceIndex_, 0, static_cast<int>(subraceNames.size()) - 1);
        if (ImGui::Combo("Subrace", &subraceIndex_, subraceNames.data(),
                         static_cast<int>(subraceNames.size()))) regenerateRequested = true;
    } else {
        const auto comboRaceSubrace = [&](const char* label, int& raceIndex, int& subraceIndex) {
            std::vector<const char*> raceNames;
            for (const auto& race : races) raceNames.push_back(race.name.c_str());
            raceIndex = std::clamp(raceIndex, 0, static_cast<int>(raceNames.size()) - 1);
            const std::string raceLabel = std::string(label) + " race##" + label;
            bool changed = ImGui::Combo(raceLabel.c_str(), &raceIndex, raceNames.data(),
                                        static_cast<int>(raceNames.size()));
            const auto& race = races[static_cast<std::size_t>(raceIndex)];
            std::vector<const char*> subraceNames;
            for (const auto& subrace : race.subraces) subraceNames.push_back(subrace.name.c_str());
            subraceIndex = std::clamp(subraceIndex, 0, static_cast<int>(subraceNames.size()) - 1);
            const std::string subraceLabel = std::string(label) + " subrace##" + label;
            changed |= ImGui::Combo(subraceLabel.c_str(), &subraceIndex, subraceNames.data(),
                                    static_cast<int>(subraceNames.size()));
            return changed;
        };
        bool parentsChanged = comboRaceSubrace("Mother", motherRaceIndex_, motherSubraceIndex_);
        parentsChanged |= comboRaceSubrace("Father", fatherRaceIndex_, fatherSubraceIndex_);
        if (parentsChanged) {
            rollParents(session);
            regenerateRequested = true;
        }
        if (ImGui::Button("Roll new parents")) {
            rollParents(session);
            regenerateRequested = true;
        }
        ImGui::SameLine();
        systems::AncestryEngine ancestry(data, session.balance());
        const auto& motherRace = races[static_cast<std::size_t>(motherRaceIndex_)];
        const auto& fatherRace = races[static_cast<std::size_t>(fatherRaceIndex_)];
        if (ancestry.canPair(motherRace.id, fatherRace.id))
            ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 1.0f), "Compatible lineage");
        else
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.35f, 1.0f), "Incompatible lineage");
    }

    std::vector<const char*> backgroundNames;
    for (const auto& background : backgrounds) backgroundNames.push_back(background.name.c_str());
    backgroundIndex_ = std::clamp(backgroundIndex_, 0, static_cast<int>(backgroundNames.size()) - 1);
    if (ImGui::Combo("Background", &backgroundIndex_, backgroundNames.data(),
                     static_cast<int>(backgroundNames.size()))) regenerateRequested = true;
    ImGui::InputText("Name", name_, sizeof(name_));
    if (regenerateRequested) regenerate(session, false);
    draft_.name = name_;

    ImGui::Separator();
    if (!draft_.attributes.empty()) {
        const auto derived = session.derived().compute(draft_);
        ImGui::Text("%s — %s", draft_.raceName.c_str(), draft_.subraceName.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("| Background: %s | Age %d / Lifespan %d", draft_.backgroundName.c_str(),
                            draft_.age, draft_.maximumLifespan);
        ImGui::TextDisabled("Potential grades are separate from numeric values. C is typical human potential.");
        ImGui::Text("Derived: Physical HP %.0f | Soul HP %.0f | Body Def %.1f | Soul Def %.1f | Speed %.2f | Move %.2f",
                    derived.maximumPhysicalHp, derived.maximumSoulHp, derived.bodyDefense,
                    derived.soulDefense, derived.attackSpeed, derived.movementSpeed);
        if (!draft_.ancestry.summary.empty()) ImGui::TextWrapped("Ancestry: %s", draft_.ancestry.summary.c_str());
        if (!draft_.history.empty()) ImGui::TextDisabled("%s", draft_.history.c_str());

        if (ImGui::BeginTable("attribute-table", 5,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Core Attribute");
            ImGui::TableSetupColumn("Numeric");
            ImGui::TableSetupColumn("Potential");
            ImGui::TableSetupColumn("XP");
            ImGui::TableSetupColumn("Background Bonus");
            ImGui::TableHeadersRow();
            for (const auto& definition : data.attributes()) {
                const auto found = draft_.attributes.find(definition.id);
                if (found == draft_.attributes.end()) continue;
                const auto& state = found->second;
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(state.name.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", core::effectiveAttributeValue(draft_, definition.id));
                ImGui::TableNextColumn();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(
                    ImGui::GetColorU32(ImVec4(0.8f, 0.8f, 0.8f, 1.0f))), "%s", state.potentialGrade.c_str());
                ImGui::TableNextColumn(); ImGui::Text("%.1f", state.experience);
                ImGui::TableNextColumn();
                const auto bonus = backgrounds[static_cast<std::size_t>(backgroundIndex_)].attributeBonuses.find(definition.id);
                if (bonus != backgrounds[static_cast<std::size_t>(backgroundIndex_)].attributeBonuses.end())
                    ImGui::Text("+%.1f", bonus->second);
                else ImGui::TextDisabled("—");
            }
            ImGui::EndTable();
        }

        ImGui::Separator();
        ImGui::Text("Spiritual Root: %s grade | %.1f", draft_.spiritualRoot.grade.c_str(),
                    draft_.spiritualRoot.currentValue);
        if (draft_.spiritualRoot.neutral) ImGui::SameLine(0.0f, 16.0f), ImGui::TextDisabled("Neutral");
        else {
            ImGui::SameLine(0.0f, 16.0f);
            for (const auto& elementId : draft_.spiritualRoot.elementalLeanings) {
                if (const auto* element = data.element(elementId)) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(
                        ImGui::GetColorU32(ImVec4(0.72f, 0.70f, 0.62f, 1.0f))), "%s", element->name.c_str());
                }
            }
        }

        if (ImGui::CollapsingHeader("Elemental affinities")) {
            if (ImGui::BeginTable("affinity-table", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Element"); ImGui::TableSetupColumn("Grade");
                ImGui::TableSetupColumn("Current"); ImGui::TableSetupColumn("Learning");
                ImGui::TableSetupColumn("Resist / Comp.");
                ImGui::TableHeadersRow();
                for (const auto& element : data.elements()) {
                    const auto affinity = draft_.affinities.find(element.id);
                    if (affinity == draft_.affinities.end()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(affinity->second.grade.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", affinity->second.currentValue);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", affinity->second.learningSpeed);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f / %.2f",
                        affinity->second.resistance, affinity->second.comprehension);
                }
                ImGui::EndTable();
            }
        }
        if (ImGui::CollapsingHeader("Anatomy")) {
            if (ImGui::BeginTable("anatomy-table", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Node"); ImGui::TableSetupColumn("Category");
                ImGui::TableSetupColumn("Weight"); ImGui::TableSetupColumn("Integrity");
                ImGui::TableHeadersRow();
                for (const auto& [id, node] : draft_.anatomy.nodes) {
                    (void)id;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.category.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", node.weight);
                    ImGui::TableNextColumn(); ImGui::Text("%.0f / %.0f%s", node.integrity,
                        node.maximumIntegrity, node.soulNode ? " (soul)" : "");
                }
                ImGui::EndTable();
            }
        }
    }

    ImGui::Separator();
    if (!message_.empty()) ImGui::TextWrapped("%s", message_.c_str());
    if (rerollsRemaining() > 0) {
        ImGui::Text("Rerolls remaining: %d", rerollsRemaining());
        if (ImGui::Button("Reroll attributes and affinities")) regenerate(session, true);
    } else {
        ImGui::TextDisabled("No rerolls remaining");
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(draft_.attributes.empty());
    if (ImGui::Button("Begin Journey")) {
        const std::string templateId = templates.empty()
            ? "frontier" : templates[static_cast<std::size_t>(templateIndex_)].id;
        draft_.name = name_;
        session.beginNewGame(draft_, templateId);
        session.setStatus("The journey begins. Review the character sheet, then explore the world.");
        screen = app::AppScreen::CharacterSheet;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Back to Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::End();
}

} // namespace terra::ui
