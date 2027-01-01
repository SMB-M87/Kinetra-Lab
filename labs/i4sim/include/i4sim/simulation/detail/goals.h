#pragma once
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/model.h"

#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace i4sim::detail {
struct PlaceOrder {
    bool by_travel{};
    float same{};
    Vec2 ahead{};

    bool prefers(Vec2 candidate, float score, Vec2 chosen, float chosen_score) const;
};

struct Goals {
    const FloorPlan &floor;
    Fleet &fleet;
    Traffic &traffic;
    PredictivePassing &passing;
    EventLog &log;
    const PerTickSettings &motion;
    std::uint64_t tick;

    void set(Mover &mover, Vec2 destination);
    void set(Mover &mover, Vec2 destination, std::vector<Vec2> route);
    void resume(Mover &mover, Vec2 destination);
    void bring_back(Mover &mover, Vec2 destination);

    void end_yield(std::size_t mover);
    std::vector<Vec2> onward_route(std::size_t mover) const;
    void redirect(std::size_t mover, std::vector<Vec2> route);

    bool reaches(const Mover &mover, Vec2 destination) const;
    Vec2 holding_position(const Mover &mover, Vec2 destination) const;

    bool parking_conflict(const Mover &mover, Vec2 position) const;

    void coordinate_parking();

    Vec2 approach(const Mover &mover, Vec2 destination) const;
    PlaceOrder place_order(Vec2 approach) const;

  private:
    void drive(Mover &mover, Vec2 destination, std::vector<Vec2> route);
    struct Claims {
        kinetra::SpatialGrid places;
        std::vector<std::size_t> owners;
    };
    Claims claimed_places() const;
    std::vector<Vec2> route_over_own_cell(const Mover &mover, Vec2 destination) const;
};
}
