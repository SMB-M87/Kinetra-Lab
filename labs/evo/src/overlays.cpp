#include "evo/overlays.h"

#include <algorithm>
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

}
