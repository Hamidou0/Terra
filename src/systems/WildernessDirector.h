#pragma once

#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "systems/WildernessEngine.h"

#include <string>
#include <vector>

namespace terra::systems {

struct WildernessPopulationContext {
    long long day{0};
    double hoursIntoDay{12.0};
    std::string townEventKind;
    int townEventSeverity{0};
    bool banditSuppressed{false};
    double ambientQi{0.2};
};

struct WildernessPopulationCounts {
    int bandits{0};
    int beasts{0};
    int travellers{0};
    int visibleResources{0};
    int hiddenResources{0};
};

struct WildernessActor {
    // bandit, beast, traveller
    std::string kind;
    std::string id;
    std::string name;
    std::string profileId;
    std::string speciesId;
    std::string lairId;
    int x{0};
    int y{0};
    bool hostile{false};
};

class WildernessDirector {
public:
    static constexpr double kBaselineBandits = 4.0;
    static constexpr double kBaselineBeasts = 5.0;
    static constexpr double kBaselineTravellers = 4.0;

    // Relax pressures toward baseline and refresh lastSimulatedDay. Cleared
    // lairs and harvest timestamps remain untouched.
    static void advanceToDay(core::WildernessDirectorState& state, long long day);

    // Monotonic formula: area size x biome x pressure x town event x time.
    static WildernessPopulationCounts expectedCounts(
        const WildernessArea& area, const registry::BiomeDefinition* biome,
        const WildernessPopulationContext& context,
        const core::WildernessDirectorState& state);

    static std::vector<WildernessActor> placeActors(
        const WildernessArea& area, const registry::GameDataRegistry& data,
        const WildernessPopulationContext& context,
        const core::WildernessDirectorState& state);

    static void recordBanditDefeat(core::WildernessDirectorState& state);
    static void recordLairCleared(core::WildernessDirectorState& state,
                                  const std::string& lairId);
    static bool isLairCleared(const core::WildernessDirectorState& state,
                              const std::string& lairId);
    static void recordBeastHunt(core::WildernessDirectorState& state);
    static void recordHarvest(core::WildernessDirectorState& state,
                              const std::string& nodeId, long long day);
    static bool resourceAvailable(const core::WildernessDirectorState& state,
                                  const WildernessResourceNode& node,
                                  long long day);

    static double banditFactor(const core::WildernessDirectorState& state,
                               const WildernessPopulationContext& context);
    static double beastFactor(const core::WildernessDirectorState& state,
                              const WildernessPopulationContext& context);
    static double travellerFactor(const core::WildernessDirectorState& state,
                                  const WildernessPopulationContext& context);
};

} // namespace terra::systems
