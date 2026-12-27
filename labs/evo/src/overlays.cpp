#include "evo/overlays.h"

#include <kinetra/simulation/point_index.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace evo {
namespace {
std::uint64_t cell_key(kinetra::GridCell cell) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.column)) << 32) |
           static_cast<std::uint32_t>(cell.row);
}

kinetra::GridCell key_cell(std::uint64_t key) {
    return {.row = static_cast<std::int32_t>(static_cast<std::uint32_t>(key & 0xffffffffu)),
            .column = static_cast<std::int32_t>(static_cast<std::uint32_t>(key >> 32))};
}

Grid ground_grid(const World &world, kinetra::Aabb area, float cell) {
    return grid_over(area, world.open_terrain() ? area : world.bounds(), cell);
}

template <typename Inside>
Grid marked_grid(const World &world, kinetra::Aabb area, float cell, Inside inside) {
    auto grid = ground_grid(world, area, cell);
    for (std::size_t index = 0; index < grid.size(); ++index)
        if (inside(grid.center(grid.cell(index))))
            grid.values()[index] = 1;
    return grid;
}

kinetra::Aabb whole_cells(kinetra::Vec2 low, kinetra::Vec2 high, float cell) {
    const kinetra::Vec2 half{cell / 2, cell / 2};
    return {kinetra::grid_cell_center(kinetra::grid_cell(low, cell), cell) - half,
            kinetra::grid_cell_center(kinetra::grid_cell(high, cell), cell) + half};
}
}

Grid grid_over(kinetra::Aabb area, kinetra::Aabb bounds, float cell) {
    if (!area.overlaps(bounds))
        return Grid({bounds.min, bounds.min}, cell);
    const kinetra::Vec2 low{std::max(area.min.x, bounds.min.x), std::max(area.min.y, bounds.min.y)};
    const kinetra::Vec2 high{std::min(area.max.x, bounds.max.x), std::min(area.max.y, bounds.max.y)};
    return Grid(whole_cells(low, high, cell), cell);
}

float largest(const Grid &grid) {
    return std::max(0.f, *std::ranges::max_element(grid.values()));
}

float overlay_cell_for(kinetra::Aabb area) {
    float cell = overlay_cell;
    while (Grid(whole_cells(area.min, area.max, cell), cell).size() > overlay_cell_limit)
        cell *= 2;
    return cell;
}

Grid food_grid(const World &world, kinetra::Aabb area, float cell) {
    auto grid = ground_grid(world, area, cell);
    for (const auto piece : world.food())
        if (const auto at = grid.cell_of(piece))
            grid.at(*at) += 1;
    return grid;
}

Grid light_grid(const World &world, kinetra::Aabb area, float cell) {
    if (std::ranges::none_of(world.camps(), [](const Camp &camp) { return camp.fire; }))
        return ground_grid(world, area, cell);
    return marked_grid(world, area, cell, [&world](kinetra::Vec2 point) { return world.lit(point); });
}

Grid smoke_grid(const World &world, kinetra::Aabb area, float cell) {
    if (std::ranges::none_of(world.camps(), [](const Camp &camp) { return camp.kiln && camp.kiln->working; }))
        return ground_grid(world, area, cell);
    return marked_grid(world, area, cell, [&world](kinetra::Vec2 point) { return world.smoky(point); });
}

Grid density_grid(const World &world, kinetra::Aabb area, float cell) {
    auto grid = ground_grid(world, area, cell);
    for (const auto &creature : world.creatures())
        if (const auto at = grid.cell_of(creature.position))
            grid.at(*at) += 1;
    return grid;
}

std::optional<Grid> richness_grid(const World &world, kinetra::Aabb area, float cell) {
    const auto *ground = world.ground();
    if (!ground || world.settings().ground.mode != GroundMode::on)
        return std::nullopt;
    const float ground_cell = world.settings().ground.cell, inside = -ground_cell / 256;
    const auto land = world.open_terrain() ? area : world.bounds().expanded({inside, inside});
    auto grid = grid_over(area, land, cell);
    const auto soil = world.open_terrain() ? grid.bounds() : whole_cells(land.min, land.max, ground_cell);
    const kinetra::Vec2 half{cell / 2, cell / 2};
    for (std::size_t index = 0; index < grid.size(); ++index) {
        const auto center = grid.center(grid.cell(index));
        if (cell == ground_cell) {
            grid.values()[index] = ground->richness(center);
            continue;
        }
        const kinetra::Vec2 low = center - half, high = center + half;
        grid.values()[index] =
            ground->mean_richness({{std::max(low.x, soil.min.x), std::max(low.y, soil.min.y)},
                                   {std::min(high.x, soil.max.x), std::min(high.y, soil.max.y)}});
    }
    return grid;
}

std::vector<FamilyLink> family_links(const World &world) {
    std::unordered_set<std::uint32_t> living;
    for (const auto &creature : world.creatures())
        living.insert(creature.id);
    std::vector<FamilyLink> links;
    for (const auto &creature : world.creatures())
        if (creature.parent != creature.id && living.contains(creature.parent))
            links.push_back({creature.parent, creature.id});
    return links;
}

void Walks::observe(const World &world) {
    const auto every =
        static_cast<std::uint64_t>(std::max(1, ticks_per_second(world.settings()) / steps_per_second));
    if (world.ticks() % every != 0)
        return;
    if (steps_.size() == steps)
        steps_.pop_front();
    auto &step = steps_.emplace_back();
    step.reserve(world.creatures().size());
    for (const auto &creature : world.creatures())
        step.emplace_back(creature.id, creature.position);
}

std::vector<kinetra::Vec2> Walks::of(std::uint32_t id) const {
    std::vector<kinetra::Vec2> path;
    for (const auto &step : steps_) {
        const auto found =
            std::ranges::lower_bound(step, id, {}, [](const auto &entry) { return entry.first; });
        if (found != step.end() && found->first == id)
            path.push_back(found->second);
    }
    return path;
}

std::vector<HeardCall> heard_calls(const World &world) {
    std::unordered_map<std::uint32_t, const Creature *> by_id;
    for (const auto &creature : world.creatures())
        by_id.emplace(creature.id, &creature);
    std::vector<HeardCall> calls;
    for (const auto &listener : world.creatures()) {
        if (!listener.heard_from)
            continue;
        if (const auto caller = by_id.find(*listener.heard_from); caller != by_id.end())
            calls.push_back({listener.position, caller->second->position, caller->second->tribe, listener.id,
                             caller->second->id});
    }
    return calls;
}

float energy_share(const Creature &creature, const WorldSettings &settings) {
    const float most = most_energy(creature, settings);
    return most > 0 ? std::clamp(creature.energy / most, 0.f, 1.f) : 0.f;
}

void Territory::observe(const World &world) {
    const double now = world.seconds();
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer)
            marks_[cell_key(kinetra::grid_cell(creature.position, overlay_cell))] = {now, creature.tribe};
    if (now - pruned_at_ >= 1 || now < pruned_at_) {
        std::erase_if(marks_,
                      [now](const auto &entry) { return now - entry.second.seconds > memory_seconds; });
        pruned_at_ = now;
    }
}

TerritoryGrid Territory::grid(const World &world, kinetra::Aabb area, float cell) const {
    auto freshness = ground_grid(world, area, cell);
    kinetra::CellGrid<std::uint8_t> tribes(freshness.bounds(), cell);
    const double now = world.seconds();
    for (const auto &[key, mark] : marks_) {
        const double age = now - mark.seconds;
        if (age < 0 || age > memory_seconds)
            continue;
        const auto at = freshness.cell_of(kinetra::grid_cell_center(key_cell(key), overlay_cell));
        if (!at)
            continue;
        const auto fresh = static_cast<float>(1 - age / memory_seconds);
        auto &value = freshness.at(*at);
        auto &tribe = tribes.at(*at);
        if (fresh > value || (fresh == value && mark.tribe < tribe)) {
            value = fresh;
            tribe = mark.tribe;
        }
    }
    std::vector<std::uint8_t> shown;
    for (std::size_t index = 0; index < freshness.size(); ++index)
        if (freshness.values()[index] > 0)
            shown.push_back(tribes.values()[index]);
    std::ranges::sort(shown);
    const auto [first, last] = std::ranges::unique(shown);
    shown.erase(first, last);
    return {std::move(freshness), std::move(tribes), std::move(shown)};
}

void Territory::clear() {
    marks_.clear();
    pruned_at_ = 0;
}

float RoadLines::passed(double seconds) const {
    return surveyed_at_ ? static_cast<float>(std::clamp(seconds - *surveyed_at_, 0., 1.)) : 1;
}

std::vector<RoadLine> RoadLines::at(double seconds) const {
    const float share = passed(seconds);
    std::vector<RoadLine> lines;
    lines.reserve(lines_.size());
    for (const auto &line : lines_) {
        auto &shown = lines.emplace_back(RoadLine{.points = {}, .closed = line.closed});
        shown.points.reserve(line.steps.size());
        for (const auto &[from, to] : line.steps)
            shown.points.push_back({.at = kinetra::lerp(from.at, to.at, share),
                                    .wear = kinetra::lerp(from.wear, to.wear, share),
                                    .shown = kinetra::lerp(from.shown, to.shown, share)});
    }
    return lines;
}

void RoadLines::clear() {
    *this = {};
}

std::vector<kinetra::GridValue> RoadLines::ways(const Roads &roads) {
    const auto &squares = roads.state().squares;
    constexpr int side = 2 * squares_around + 1;
    std::array<std::size_t, side> first{};
    const auto around = [&](const RoadSquare &middle) {
        float wear = 0;
        for (int column = 0; column < side; ++column) {
            RoadSquare edge{.column = middle.column + column - squares_around,
                            .row = middle.row - squares_around};
            const auto lowest = edge.place();
            edge.row = middle.row + squares_around;
            const auto highest = edge.place();
            auto &at = first[static_cast<std::size_t>(column)];
            while (at < squares.size() && squares[at].place() < lowest)
                ++at;
            for (auto next = at; next < squares.size() && squares[next].place() <= highest; ++next)
                wear += squares[next].wear;
        }
        return wear / (side * side);
    };
    std::vector<kinetra::GridValue> found;
    std::vector<std::int64_t> places;
    for (const auto &one : squares) {
        if (one.wear < least_wear)
            continue;
        const bool was = std::ranges::binary_search(ways_, one.place());
        if (one.wear < (was ? stays_above : stands_out_above) * around(one))
            continue;
        found.push_back({.cell = {.row = one.row, .column = one.column}, .value = one.wear});
        places.push_back(one.place());
    }
    ways_ = std::move(places);
    return found;
}

void RoadLines::observe(const World &world) {
    const auto *roads = world.roads();
    if (!roads || roads->settings().mode != RoadMode::on)
        return;
    const double now = world.seconds();
    const auto second = world.ticks() / static_cast<std::uint64_t>(ticks_per_second(world.settings()));
    const bool first = !surveyed_at_;
    if (!first && second == second_)
        return;
    const float faded = first ? 1 : static_cast<float>((now - *surveyed_at_) / fade_seconds);
    second_ = second;
    const auto before = at(now);

    std::vector<kinetra::Vec2> places;
    std::vector<RoadPoint> earlier;
    for (const auto &line : before)
        for (const auto &point : line.points) {
            places.push_back(point.at);
            earlier.push_back(point);
        }
    kinetra::PointIndex index(roads->settings().square);
    index.rebuild(places);
    std::vector<bool> goes_on(earlier.size());
    std::vector<std::size_t> near;
    const auto known = [&](kinetra::Vec2 at) {
        near.clear();
        index.query({at - kinetra::Vec2{same_place, same_place}, at + kinetra::Vec2{same_place, same_place}},
                    near);
        std::optional<std::size_t> nearest;
        float least = same_place;
        for (const auto one : near) {
            const float away = kinetra::distance(places[one], at);
            if (away > same_place)
                continue;
            goes_on[one] = true;
            if (away < least || (away == least && (!nearest || one < *nearest))) {
                nearest = one;
                least = away;
            }
        }
        return nearest;
    };

    const auto squares = ways(*roads);
    lines_.clear();
    for (const auto &ridge :
         kinetra::ridge_lines(squares, {.threshold = least_wear, .cell_size = roads->settings().square})) {
        auto &line = lines_.emplace_back(Line{.steps = {}, .closed = ridge.closed});
        line.steps.reserve(ridge.points.size());
        for (const auto &[at, wear] : ridge.points) {
            RoadPoint from{.at = at, .wear = wear, .shown = first ? 1.f : 0.f};
            if (const auto same = known(at))
                from = earlier[*same];
            line.steps.push_back({from, {.at = at, .wear = wear, .shown = std::min(1.f, from.shown + faded)}});
        }
    }

    std::size_t start = 0;
    for (const auto &line : before) {
        const auto count = line.points.size();
        const auto leaves = [&](std::size_t at) {
            return !goes_on[start + at] && line.points[at].shown > 0;
        };
        Line leaving;
        const auto add = [&](std::size_t at) {
            const auto &point = line.points[at];
            auto fainter = point;
            fainter.shown = std::max(0.f, point.shown - faded);
            leaving.steps.push_back({point, fainter});
        };
        for (std::size_t at = 0; at < count; ++at) {
            if (leaves(at)) {
                if (leaving.steps.empty() && at > 0)
                    add(at - 1);
                add(at);
                continue;
            }
            if (leaving.steps.empty())
                continue;
            add(at);
            lines_.push_back(std::exchange(leaving, {}));
        }
        if (!leaving.steps.empty())
            lines_.push_back(std::move(leaving));
        start += count;
    }
    surveyed_at_ = now;
    ++surveys_;
}

}
