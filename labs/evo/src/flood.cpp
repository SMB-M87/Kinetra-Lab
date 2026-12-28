#include "evo/flood.h"

#include "evo/world.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <optional>
#include <vector>

namespace evo {
namespace {
constexpr int cells_across = 40;
constexpr int cells_looked_round = 3;
constexpr float body_step = 0.125f;
constexpr float at_the_edge = 0.999f;
constexpr float wet_feet = 0.25f;

float cell_of(const Flood &flood, float body) {
    return 2 * (flood.radius + body) / static_cast<float>(cells_across - 4);
}

kinetra::Vec2 origin_of(const Flood &flood, float body) {
    const float half = cell_of(flood, body) * static_cast<float>(cells_across) / 2;
    return flood.center - kinetra::Vec2{half, half};
}

kinetra::WeightedGrid ground_of(const Flood &flood, float body, const WayOut::Land &land) {
    const float cell = cell_of(flood, body), across = cell * static_cast<float>(cells_across);
    kinetra::WeightedGrid grid({across, across}, {cell, cell});
    const auto origin = origin_of(flood, body);
    for (int id = 0; id < grid.width() * grid.height(); ++id)
        if (!land(origin + grid.center(id), body))
            grid.block(id);
    return grid;
}

kinetra::DistanceField field_of(const Flood &flood, float body, const kinetra::WeightedGrid &grid) {
    std::vector<kinetra::Vec2> dry;
    const auto origin = origin_of(flood, body);
    for (int id = 0; id < grid.width() * grid.height(); ++id)
        if (!grid.blocked(id) && !flood.covers(origin + grid.center(id), body))
            dry.push_back(grid.center(id));
    return {grid, dry};
}
}

float WayOut::body_class(float radius) {
    const float below = body_step * static_cast<float>(static_cast<int>(radius / body_step));
    return below < radius ? below + body_step : below;
}

WayOut::WayOut(const Flood &flood, float body, const Land &land)
    : center_(flood.center), origin_(origin_of(flood, body)), radius_(flood.radius), body_(body),
      cell_(cell_of(flood, body)), grid_(ground_of(flood, body, land)), field_(field_of(flood, body, grid_)) {
}

kinetra::Vec2 WayOut::direction(kinetra::Vec2 position) const {
    const auto outward = kinetra::normalized(position - center_);
    const auto straight = outward == kinetra::Vec2{} ? kinetra::Vec2{1, 0} : outward;
    const auto at = position - origin_;
    const auto edge = center_ + straight * (radius_ + body_) - origin_;
    const kinetra::Vec2 beside_line{cell_ / 4, cell_ / 4};
    if (grid_.clear(at, edge, beside_line))
        return straight;
    const auto own = kinetra::grid_cell(at, cell_);
    const auto cell = [&](int column, int row) -> std::optional<int> {
        if (column < 0 || row < 0 || column >= grid_.width() || row >= grid_.height())
            return std::nullopt;
        const int id = row * grid_.width() + column;
        return field_.reachable(id) ? std::optional{id} : std::nullopt;
    };
    std::optional<int> next;
    if (const auto here = cell(own.column, own.row)) {
        double soonest = field_.time(*here);
        for (int aside = -1; aside <= 1; ++aside)
            for (int above = -1; above <= 1; ++above) {
                const auto beside = cell(own.column + aside, own.row + above);
                if (beside && field_.time(*beside) < soonest) {
                    soonest = field_.time(*beside);
                    next = beside;
                }
            }
        if (!next)
            next = here;
    } else {
        float nearest = 0;
        for (int aside = -cells_looked_round; aside <= cells_looked_round; ++aside)
            for (int above = -cells_looked_round; above <= cells_looked_round; ++above)
                if (const auto beside = cell(own.column + aside, own.row + above)) {
                    const float away = kinetra::distance(at, grid_.center(*beside));
                    if (!next || away < nearest) {
                        nearest = away;
                        next = beside;
                    }
                }
    }
    return next ? kinetra::normalized(grid_.center(*next) - at) : straight;
}

bool World::flood_reaches(kinetra::Vec2 point) const {
    return kinetra::finite(point) && (open_ || bounds_.overlaps({point, point}));
}

bool World::start_flood(kinetra::Vec2 point) {
    if (flood_ || !flood_reaches(point))
        return false;
    flood_ = Flood{.center = point,
                   .radius = settings_.flood_radius,
                   .ticks_left = kinetra::ticks_in(settings_.flood_seconds,
                                                   1.0 / static_cast<double>(settings_.tick_seconds))};
    for (auto &camp : camps_)
        if (camp.fire && flooded(camp.center)) {
            camp.fire = false;
            camp.burn_left = 0;
            chronicle_.push_back({ticks_, EventKind::fire_out, camp.tribe});
        }
    ++tally_.floods;
    return true;
}

void World::CountFlood::run(World &world) const {
    if (!world.flood_ || --world.flood_->ticks_left > 0)
        return;
    world.flood_.reset();
    world.ways_out_.clear();
    if (world.plants_)
        world.plants_->set_marks(world.plant_marks());
}

const WayOut &World::way_out(float radius) {
    const float body = WayOut::body_class(radius);
    const auto known = std::ranges::find(ways_out_, body, &WayOut::body);
    if (known != ways_out_.end())
        return *known;
    explore(flood_->box(4 * body));
    return ways_out_.emplace_back(*flood_, body,
                                  [this](kinetra::Vec2 point, float reach) { return on_land(point, reach); });
}

void World::travel_by_water(Creature &creature, kinetra::Vec2 step, float wash) {
    const auto before = creature.position;
    const float least = flood_->radius + radius_of(creature);
    const auto in_water = [&] {
        return kinetra::distance(creature.position, flood_->center) < least * at_the_edge;
    };
    if (in_water()) {
        if (wash > 0)
            step = way_out(radius_of(creature)).direction(before) * wash;
        const auto offset = before - flood_->center;
        if (kinetra::length(offset) > least - radius_of(creature) * wet_feet) {
            const auto outward = kinetra::normalized(offset);
            step -= outward * std::min(kinetra::dot(step, outward), 0.f);
        }
        if (wash > 0)
            creature.velocity = step * (settings_.flood_wash / wash);
        walk(creature, step);
        return;
    }
    const auto offset = before + step - flood_->center;
    const float away = kinetra::length(offset);
    if (away < least) {
        const auto outward = away > 0 ? offset / away : kinetra::Vec2{1, 0};
        step = flood_->center + outward * least - before;
        const float inward = kinetra::dot(creature.velocity, outward);
        if (inward < 0)
            creature.velocity -= outward * inward;
    }
    walk(creature, step);
    if (in_water()) {
        creature.position = before;
        creature.velocity = {};
    }
}

bool World::on_land(kinetra::Vec2 point, float radius) const {
    return kinetra::finite(point) &&
           (open_ || bounds_.expanded({-radius, -radius}).overlaps({point, point})) &&
           off_rocks(point, radius);
}

bool World::can_stand(kinetra::Vec2 point, float radius) const {
    return on_land(point, radius) && !flooded(point, radius);
}

}
