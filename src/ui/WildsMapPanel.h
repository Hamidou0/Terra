#pragma once

#include "TownProjection.h"
#include "app/GameSession.h"
#include "systems/TownWalkController.h"
#include "systems/WildsMapEngine.h"

#include <string>

namespace terra::ui {

// Walkable local wilderness scene. The generator is deterministic from the
// location id, and the walk controller is transient: saving outdoors keeps the
// location id, and loading rebuilds the map at its entrance.
class WildsMapPanel {
public:
    void draw(app::GameSession& session, float width, float height);

private:
    void resetFor(app::GameSession& session,
                  const registry::LocationDefinition& location,
                  const registry::TownDefinition& town);
    void drawMap(app::GameSession& session, const registry::LocationDefinition& location,
                 float width, float height);
    void drawInspector(app::GameSession& session,
                       const registry::LocationDefinition& location);
    void startWalkTo(const systems::GridPoint& target);
    systems::GridPoint playerCell() const;

    std::string locationId_;
    systems::WildsMap map_;
    systems::TownWalkController walk_;
    TownProjection projection_;
    float zoom_{1.0f};
    TownPoint pan_{0.0f, 0.0f};
    bool fitPending_{true};
};

} // namespace terra::ui
