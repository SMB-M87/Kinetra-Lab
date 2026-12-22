#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/model.h"

#include <algorithm>
#include <cstddef>

namespace i4sim {
namespace {
std::optional<int> on_floor(int cell) {
    return cell < 0 ? std::nullopt : std::optional{cell};
}

Mover standing_mover(const MoverDefinition &definition, float length_scale) {
    Mover mover;
    mover.definition = definition;
    mover.body.half_extents = mover_spec(definition.model).dimension * length_scale / 2;
    mover.body.position = definition.position + mover.body.half_extents;
    return mover;
}

bool any_station_supports(const Blueprint &floor, Interaction interaction) {
    return std::ranges::any_of(floor.producers, [interaction](const ProducerDefinition &station) {
        return supports(station.model, interaction);
    });
}

bool missing(const Blueprint &floor, Model model) {
    for (const auto product : {ProductKind::trimmer, ProductKind::personalized})
        for (const auto interaction : recipe(product))
            if (supports(model, interaction) && !any_station_supports(floor, interaction))
                return true;
    return false;
}
}

std::vector<FloorProblem> floor_problems(const Blueprint &floor) {
    const detail::FloorPlan plan(floor);
    const auto &grid = plan.grid();
    std::vector<FloorProblem> problems;
    if (floor.movers.empty())
        problems.push_back({FloorProblemKind::no_movers, {}, {}, {}});
    for (const auto model : {Model::kuka, Model::staubli, Model::viper, Model::manuel})
        if (missing(floor, model))
            problems.push_back({FloorProblemKind::station_missing, {}, {}, model});
    std::vector<Mover> movers;
    for (std::size_t i = 0; i < floor.movers.size(); ++i) {
        movers.push_back(standing_mover(floor.movers[i], floor.length_scale));
        if (const int cell = grid.cell(movers.back().body.position); grid.blocked(cell))
            problems.push_back(
                {FloorProblemKind::mover_blocked, Piece{PieceKind::mover, i}, on_floor(cell), {}});
    }
    for (std::size_t i = 0; i < floor.producers.size(); ++i) {
        const auto goal = plan.processing_goal(floor.producers[i].processing_position);
        const int cell = grid.cell(goal);
        const auto reaches = [&](const Mover &mover) {
            return !detail::clearance_route(plan, mover, goal, {}, true).empty();
        };
        if (grid.blocked(cell) || (!movers.empty() && std::ranges::none_of(movers, reaches)))
            problems.push_back(
                {FloorProblemKind::stop_unreachable, Piece{PieceKind::station, i}, on_floor(cell), {}});
    }
    return problems;
}
}
