#pragma once

#include "ItemFilter.h"
#include "app/GameSession.h"
#include "core/Character.h"

#include <string>

namespace terra::ui {

class CharacterCreationScreen {
public:
    void draw(app::GameSession& session, app::AppScreen& screen);
    // Resets the draft and selects normal character creation or Master Mode.
    void startFresh(bool masterMode);

private:
    void ensureInitialized(app::GameSession& session);
    void regenerate(app::GameSession& session, bool consumeReroll);
    void rollParents(app::GameSession& session);
    void applyMaxedBuild(app::GameSession& session);
    void drawMasterEditor(app::GameSession& session);
    int rerollsRemaining() const;

    bool initialized_{false};
    bool masterMode_{false};
    int step_{0};
    bool hardcore_{false};
    core::Character draft_;
    core::ParentProfile mother_;
    core::ParentProfile father_;
    int raceIndex_{0};
    int subraceIndex_{0};
    int backgroundIndex_{0};
    int templateIndex_{0};
    int motherRaceIndex_{0};
    int motherSubraceIndex_{0};
    int fatherRaceIndex_{0};
    int fatherSubraceIndex_{0};
    bool useParents_{false};
    char name_[96]{"New Cultivator"};
    ItemFilterState masterItemFilter_;
    int masterRealmIndex_{0};
    int masterRealmStage_{0};
    int masterGoldGrant_{1000};
    int masterItemAddQuantity_{1};
    std::string message_;
};

} // namespace terra::ui
