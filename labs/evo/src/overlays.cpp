#include "evo/overlays.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace evo {
namespace {
/// The key of the overlay_cell cell holding `point`.
std::uint64_t cell_key(kinetra::Vec2 point) {
    const auto column = static_cast<std::int32_t>(std::floor(point.x / overlay_cell));
    const auto row = static_cast<std::int32_t>(std::floor(point.y / overlay_cell));
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(column)) << 32) |
           static_cast<std::uint32_t>(row);
}

/// The center of the overlay_cell cell of `key`.
kinetra::Vec2 cell_center(std::uint64_t key) {
    const auto column = static_cast<std::int32_t>(static_cast<std::uint32_t>(key >> 32));
    const auto row = static_cast<std::int32_t>(static_cast<std::uint32_t>(key & 0xffffffffu));
    return {(static_cast<float>(column) + 0.5f) * overlay_cell,
            (static_cast<float>(row) + 0.5f) * overlay_cell};
}

/// A grid over `area` with 1 in each cell whose center `inside` holds.
template <typename Inside>
Grid marked_grid(const World &world, kinetra::Aabb area, float cell, Inside inside) {
    auto grid = grid_over(area, world.bounds(), cell);
    for (int row = 0; row < grid.rows; ++row)
        for (int column = 0; column < grid.columns; ++column)
            if (inside(grid.box(column, row).center()))
                grid.values[static_cast<std::size_t>(row * grid.columns + column)] = 1;
    return grid;
}
} // namespace

kinetra::Aabb Grid::box(int column, int row) const {
    const kinetra::Vec2 low{corner.x + static_cast<float>(column) * cell,
                            corner.y + static_cast<float>(row) * cell};
    return {low, low + kinetra::Vec2{cell, cell}};
}

std::ptrdiff_t Grid::index_of(kinetra::Vec2 point) const {
    const auto column = static_cast<int>(std::floor((point.x - corner.x) / cell));
    const auto row = static_cast<int>(std::floor((point.y - corner.y) / cell));
    if (column < 0 || row < 0 || column >= columns || row >= rows)
        return -1;
    return static_cast<std::ptrdiff_t>(row) * columns + column;
}

float Grid::largest() const {
    return values.empty() ? 0.f : *std::ranges::max_element(values);
}

Grid grid_over(kinetra::Aabb area, kinetra::Aabb bounds, float cell) {
    Grid grid;
    grid.cell = cell;
    if (!(cell > 0) || !area.overlaps(bounds))
        return grid;
    const kinetra::Vec2 low{std::max(area.min.x, bounds.min.x), std::max(area.min.y, bounds.min.y)};
    const kinetra::Vec2 high{std::min(area.max.x, bounds.max.x), std::min(area.max.y, bounds.max.y)};
    grid.corner = {std::floor(low.x / cell) * cell, std::floor(low.y / cell) * cell};
    grid.columns = std::max(1, static_cast<int>(std::ceil((high.x - grid.corner.x) / cell)));
    grid.rows = std::max(1, static_cast<int>(std::ceil((high.y - grid.corner.y) / cell)));
    grid.values.assign(static_cast<std::size_t>(grid.columns) * static_cast<std::size_t>(grid.rows), 0.f);
    return grid;
}

float overlay_cell_for(kinetra::Aabb area) {
    const auto size = area.max - area.min;
    float cell = overlay_cell;
    // One cell more on each axis than the area holds, as grid_over() rounds its corner down.
    while ((std::floor(size.x / cell) + 2) * (std::floor(size.y / cell) + 2) >
           static_cast<float>(overlay_cell_limit))
        cell *= 2;
    return cell;
}

Grid food_grid(const World &world, kinetra::Aabb area, float cell) {
    auto grid = grid_over(area, world.bounds(), cell);
    for (const auto piece : world.food())
        if (const auto index = grid.index_of(piece); index >= 0)
            grid.values[static_cast<std::size_t>(index)] += 1;
    return grid;
}

Grid light_grid(const World &world, kinetra::Aabb area, float cell) {
    if (std::ranges::none_of(world.camps(), [](const Camp &camp) { return camp.fire; }))
        return grid_over(area, world.bounds(), cell);
    return marked_grid(world, area, cell, [&world](kinetra::Vec2 point) { return world.lit(point); });
}

Grid smoke_grid(const World &world, kinetra::Aabb area, float cell) {
    if (std::ranges::none_of(world.camps(), [](const Camp &camp) { return camp.kiln && camp.kiln->working; }))
        return grid_over(area, world.bounds(), cell);
    return marked_grid(world, area, cell, [&world](kinetra::Vec2 point) { return world.smoky(point); });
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
            calls.push_back({listener.position, caller->second->position, caller->second->tribe});
    }
    return calls;
}

float energy_share(const Creature &creature, const WorldSettings &settings) {
    if (!(settings.energy_limit > 0))
        return 0;
    return std::clamp(creature.energy / settings.energy_limit, 0.f, 1.f);
}

void Territory::observe(const World &world) {
    const double now = world.seconds();
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer)
            marks_[cell_key(creature.position)] = {now, creature.tribe};
    // Forgetting walks every mark, so it runs once a simulated second.
    if (now - pruned_at_ >= 1 || now < pruned_at_) {
        std::erase_if(marks_,
                      [now](const auto &entry) { return now - entry.second.seconds > memory_seconds; });
        pruned_at_ = now;
    }
}

TerritoryGrid Territory::grid(const World &world, kinetra::Aabb area, float cell) const {
    TerritoryGrid territory{grid_over(area, world.bounds(), cell), {}, {}};
    auto &freshness = territory.freshness;
    territory.tribes.assign(freshness.values.size(), 0);
    const double now = world.seconds();
    for (const auto &[key, mark] : marks_) {
        const double age = now - mark.seconds;
        if (age < 0 || age > memory_seconds)
            continue;
        const auto index = freshness.index_of(cell_center(key));
        if (index < 0)
            continue;
        const auto fresh = static_cast<float>(1 - age / memory_seconds);
        auto &value = freshness.values[static_cast<std::size_t>(index)];
        // The freshest mark wins; at a tie the lower tribe, so the grid does not hang on the
        // order of the map.
        auto &tribe = territory.tribes[static_cast<std::size_t>(index)];
        if (fresh > value || (fresh == value && mark.tribe < tribe)) {
            value = fresh;
            tribe = mark.tribe;
        }
    }
    for (std::size_t index = 0; index < freshness.values.size(); ++index)
        if (freshness.values[index] > 0)
            territory.shown.push_back(territory.tribes[index]);
    std::ranges::sort(territory.shown);
    const auto [first, last] = std::ranges::unique(territory.shown);
    territory.shown.erase(first, last);
    return territory;
}

void Territory::clear() {
    marks_.clear();
    pruned_at_ = 0;
}

} // namespace evo
