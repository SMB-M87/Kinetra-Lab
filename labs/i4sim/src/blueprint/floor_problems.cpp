#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/model.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

namespace i4sim {
namespace {
constexpr std::array products{ProductKind::trimmer, ProductKind::personalized};

std::optional<int> known(int cell) {
    return cell < 0 ? std::nullopt : std::optional{cell};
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

struct Place {
    Mover mover;
    int cell{}, floor_area{};
    std::set<int> exits, areas;
    bool as_center{};
};
struct Standing {
    Model model{};
    Vec2 position;
    const Place *place{};
};

class Reach {
  public:
    Reach(const Blueprint &floor, const detail::FloorPlan &plan) : floor_(floor), plan_(plan) {}

    const Place &place(Model model, Vec2 position) {
        const auto [at, added] = places_.try_emplace({model, position.x, position.y});
        if (added)
            at->second = found(model, position);
        return at->second;
    }
    const Place &place(Standing &standing) {
        if (!standing.place)
            standing.place = &place(standing.model, standing.position);
        return *standing.place;
    }
    bool reaches(const Place &from, const Place &to) const {
        if (from.floor_area != to.floor_area)
            return false;
        const bool joined = std::ranges::find_first_of(from.areas, to.areas) != from.areas.end();
        const auto &body = from.mover.body;
        const bool neighbors =
            from.cell == to.cell || from.exits.contains(to.cell) || to.exits.contains(from.cell);
        if (from.as_center && to.as_center && !neighbors && (joined || fits_cell(body.half_extents)))
            return joined;
        if (!joined && !plan_.grid().clear(body.position, to.mover.body.position, body.half_extents))
            return false;
        return !detail::clearance_route(plan_, from.mover, to.mover.body.position, {}, true).empty();
    }

  private:
    Place found(Model model, Vec2 position) {
        const auto &grid = plan_.grid();
        Place place;
        place.mover.definition.model = model;
        place.mover.body.half_extents = mover_spec(model).dimension * floor_.length_scale / 2;
        place.mover.body.position = position;
        place.cell = grid.cell(position);
        place.floor_area = plan_.area(position);
        const Vec2 half = place.mover.body.half_extents;
        if (grid.blocked(place.cell))
            return place;
        place.exits = exits(position, half);
        for (const int cell : place.exits)
            place.areas.insert(area_of(model, half, cell));
        const Vec2 center = grid.center(place.cell);
        place.as_center = position == center || std::ranges::includes(place.exits, exits(center, half));
        return place;
    }
    bool fits_cell(Vec2 half_extents) const {
        const Vec2 size = half_extents * 2, cell = plan_.cell_size();
        return size.x <= cell.x && size.y <= cell.y;
    }
    std::set<int> exits(Vec2 position, Vec2 half_extents) const {
        const int own = plan_.grid().cell(position);
        std::set<int> cells;
        plan_.grid().search(
            position,
            [&](int cell) {
                if (cell != own)
                    cells.insert(cell);
                return false;
            },
            [&cells](int) { return cells.empty(); }, half_extents);
        return cells;
    }
    int area_of(Model model, Vec2 half_extents, int cell) {
        const auto &grid = plan_.grid();
        auto &areas = areas_[model];
        areas.resize(std::size_t(grid.width()) * std::size_t(grid.height()), -1);
        if (areas[std::size_t(cell)] < 0)
            grid.search(
                grid.center(cell),
                [&areas, cell](int reached) {
                    areas[std::size_t(reached)] = cell;
                    return false;
                },
                {}, half_extents);
        return areas[std::size_t(cell)];
    }

    const Blueprint &floor_;
    const detail::FloorPlan &plan_;
    std::map<Model, std::vector<int>> areas_;
    std::map<std::tuple<Model, float, float>, Place> places_;
};

struct Stop {
    std::size_t station{};
    Vec2 goal;
    int cell{};
};
bool stops_at(Reach &reach, std::vector<Standing> &movers, Vec2 goal) {
    std::array<Standing, std::size_t(Model::manuel) + 1> goals;
    return std::ranges::any_of(movers, [&](Standing &mover) {
        auto &stop = goals[std::size_t(mover.model)];
        if (!stop.place)
            stop = {mover.model, goal};
        return reach.reaches(reach.place(mover), reach.place(stop));
    });
}
struct Carrier {
    std::size_t start{};
    Model model{};
    Vec2 position;
    std::optional<bool> arrives;
};
std::vector<Carrier> carriers_at(const std::vector<Standing> &movers, const Stop &stop) {
    std::vector<Carrier> carriers;
    for (const auto &mover : movers)
        if (std::ranges::find(carriers, mover.model, &Carrier::model) == carriers.end())
            carriers.push_back({stop.station, mover.model, stop.goal, {}});
    return carriers;
}
bool arrives(Reach &reach, std::vector<Standing> &movers, Carrier &carrier) {
    if (!carrier.arrives) {
        const auto &goal = reach.place(carrier.model, carrier.position);
        carrier.arrives = std::ranges::any_of(movers, [&](Standing &mover) {
            return mover.model == carrier.model && reach.reaches(reach.place(mover), goal);
        });
    }
    return *carrier.arrives;
}
std::vector<FloorProblem> stations_apart(const Blueprint &floor, Reach &reach, std::vector<Standing> &movers,
                                         const std::vector<Stop> &reached) {
    std::vector<FloorProblem> problems;
    std::vector<Carrier> carriers;
    for (const auto &stop : reached)
        if (starts_order(floor.producers[stop.station]))
            std::ranges::move(carriers_at(movers, stop), std::back_inserter(carriers));
    for (const auto &stop : reached) {
        const auto stranded = std::ranges::find_if(carriers, [&](Carrier &carrier) {
            return !reach.reaches(reach.place(carrier.model, carrier.position),
                                  reach.place(carrier.model, stop.goal)) &&
                   arrives(reach, movers, carrier);
        });
        if (stranded != carriers.end())
            problems.push_back({FloorProblemKind::stations_apart, Piece{PieceKind::station, stop.station},
                                stop.cell, stranded->model, Piece{PieceKind::station, stranded->start}});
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
    std::vector<Standing> movers;
    for (std::size_t i = 0; i < floor.movers.size(); ++i) {
        const auto &[id, model, corner] = floor.movers[i];
        movers.push_back({model, corner + mover_spec(model).dimension * floor.length_scale / 2});
        if (const int cell = grid.cell(movers.back().position); grid.blocked(cell))
            problems.push_back(
                {FloorProblemKind::mover_blocked, Piece{PieceKind::mover, i}, known(cell), {}});
    }
    Reach reach(floor, plan);
    std::vector<Stop> reached;
    for (std::size_t i = 0; i < floor.producers.size(); ++i) {
        const auto goal = plan.processing_goal(floor.producers[i].processing_position);
        const int cell = grid.cell(goal);
        if (grid.blocked(cell) || (!movers.empty() && !stops_at(reach, movers, goal)))
            problems.push_back(
                {FloorProblemKind::stop_unreachable, Piece{PieceKind::station, i}, known(cell), {}});
        else
            reached.push_back({i, goal, cell});
    }
    std::ranges::move(stations_apart(floor, reach, movers, reached), std::back_inserter(problems));
    return problems;
}
}
