#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/model.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>

namespace i4sim {
namespace {
constexpr std::array products{ProductKind::trimmer, ProductKind::personalized};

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
    for (const auto product : products)
        for (const auto interaction : recipe(product))
            if (supports(model, interaction) && !any_station_supports(floor, interaction))
                return true;
    return false;
}

bool starts_order(const ProducerDefinition &station) {
    return std::ranges::any_of(products, [&station](ProductKind product) {
        return supports(station.model, recipe(product).front());
    });
}

bool reaches(const detail::FloorPlan &plan, const Mover &mover, Vec2 goal) {
    return !detail::clearance_route(plan, mover, goal, {}, true).empty();
}

struct Stop {
    std::size_t station{};
    Vec2 goal;
    int cell{};
};
struct Carrier {
    std::size_t start{};
    Mover mover;
    std::optional<bool> arrives;
};
std::vector<Carrier> carriers_at(const std::vector<Mover> &movers, std::size_t start, Vec2 goal) {
    std::vector<Carrier> carriers;
    for (const auto &mover : movers)
        if (std::ranges::none_of(carriers, [&mover](const Carrier &carrier) {
                return carrier.mover.definition.model == mover.definition.model;
            })) {
            carriers.push_back({start, mover, {}});
            carriers.back().mover.body.position = goal;
        }
    return carriers;
}
bool arrives(const detail::FloorPlan &plan, const std::vector<Mover> &movers, Carrier &carrier) {
    if (!carrier.arrives)
        carrier.arrives = std::ranges::any_of(movers, [&](const Mover &mover) {
            return mover.definition.model == carrier.mover.definition.model &&
                   reaches(plan, mover, carrier.mover.body.position);
        });
    return *carrier.arrives;
}
std::vector<FloorProblem> stations_apart(const Blueprint &floor, const detail::FloorPlan &plan,
                                         const std::vector<Mover> &movers, const std::vector<Stop> &reached) {
    std::vector<FloorProblem> problems;
    std::vector<Carrier> carriers;
    for (const auto &stop : reached)
        if (starts_order(floor.producers[stop.station]))
            std::ranges::move(carriers_at(movers, stop.station, stop.goal), std::back_inserter(carriers));
    for (const auto &stop : reached) {
        const auto stranded = std::ranges::find_if(carriers, [&](Carrier &carrier) {
            return !reaches(plan, carrier.mover, stop.goal) && arrives(plan, movers, carrier);
        });
        if (stranded != carriers.end())
            problems.push_back({FloorProblemKind::stations_apart, Piece{PieceKind::station, stop.station},
                                stop.cell, stranded->mover.definition.model,
                                Piece{PieceKind::station, stranded->start}});
    }
    return problems;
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
    std::vector<Stop> reached;
    for (std::size_t i = 0; i < floor.producers.size(); ++i) {
        const auto goal = plan.processing_goal(floor.producers[i].processing_position);
        const int cell = grid.cell(goal);
        const auto stops_here = [&](const Mover &mover) { return reaches(plan, mover, goal); };
        if (grid.blocked(cell) || (!movers.empty() && std::ranges::none_of(movers, stops_here)))
            problems.push_back(
                {FloorProblemKind::stop_unreachable, Piece{PieceKind::station, i}, on_floor(cell), {}});
        else
            reached.push_back({i, goal, cell});
    }
    std::ranges::move(stations_apart(floor, plan, movers, reached), std::back_inserter(problems));
    return problems;
}
}
