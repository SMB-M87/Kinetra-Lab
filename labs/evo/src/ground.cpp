#include "evo/ground.h"

#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace evo {
namespace {
constexpr std::uint32_t ground_stream = 0x47524e44u;

float worn_by_a_meal(const GroundSettings &settings, float food_per_second, kinetra::Vec2 half_extents) {
    const float area = 4 * half_extents.x * half_extents.y;
    const float in_a_cell = food_per_second * settings.cell * settings.cell / area;
    return in_a_cell > 0 ? 1 / (settings.recovery_seconds * in_a_cell * settings.balance) : 0.f;
}

kinetra::GridCell grid_cell_of(std::pair<int, int> cell) {
    return {.row = cell.second, .column = cell.first};
}
}

std::string_view ground_mode_name(GroundMode mode) {
    switch (mode) {
    case GroundMode::off:
        return "off";
    case GroundMode::watch:
        return "watch";
    case GroundMode::on:
        return "on";
    }
    throw std::invalid_argument("Unknown mode of the ground");
}

std::optional<GroundMode> ground_mode_named(std::string_view name) {
    for (const auto mode : ground_modes)
        if (name == ground_mode_name(mode))
            return mode;
    return std::nullopt;
}

void validate(const GroundSettings &settings) {
    const auto within = [](float value, float least, float most) { return value >= least && value <= most; };
    if (std::ranges::find(ground_modes, settings.mode) == ground_modes.end())
        throw std::invalid_argument("Unknown mode of the ground");
    if (!(within(settings.cell, 1, 1024) && within(settings.balance, 0.01f, 100) &&
          within(settings.recovery_seconds, 1, 1e6f) && within(settings.richest, 1, 100) &&
          within(settings.feet, 0, 100) && within(settings.ash, 0, 100) && within(settings.smoke, 0, 100) &&
          within(settings.river_reach, 0, 1e6f) &&
          std::ranges::all_of(settings.places, [&](const GroundPlace &place) {
              return place.richness >= 0 && within(place.recovery, 0, 100);
          })))
        throw std::invalid_argument("Invalid settings of the ground");
    for (const auto region : all_regions)
        if (settings.richest < settings.places.at(static_cast<std::size_t>(region)).richness)
            throw std::invalid_argument("Invalid settings of the ground: 'richest' is lower than '" +
                                        std::string(region_name(region)) + "_richness'");
}

std::optional<Region> ground_region(const GroundSettings &settings, kinetra::Vec2 point) {
    if (region_in_sight(Region::river, point, settings.river_reach))
        return Region::river;
    for (const auto region : {Region::meadow, Region::maze, Region::rift})
        if (region_in_sight(region, point, 0))
            return region;
    return std::nullopt;
}

GroundPlace ground_place(const GroundSettings &settings, kinetra::Vec2 point) {
    const auto region = ground_region(settings, point);
    return region ? settings.places.at(static_cast<std::size_t>(*region)) : ordinary_ground;
}

Ground::Ground(const GroundSettings &settings, float food_per_second, kinetra::Vec2 half_extents,
               std::uint32_t seed, bool with_places)
    : Ground(settings, food_per_second, half_extents, GroundState{{}, 0, std::mt19937(seed + ground_stream)},
             with_places) {
}

Ground::Ground(const GroundSettings &settings, float food_per_second, kinetra::Vec2 half_extents,
               GroundState state, bool with_places)
    : settings_(settings), meal_(worn_by_a_meal(settings, food_per_second, half_extents)),
      second_(1 / settings.recovery_seconds), with_places_(with_places), state_(std::move(state)) {
}

Ground::Cell Ground::cell_at(kinetra::Vec2 point) const {
    const auto cell = kinetra::grid_cell(point, settings_.cell);
    return {cell.column, cell.row};
}

GroundPlace Ground::own(Cell cell) const {
    if (!with_places_)
        return ordinary_ground;
    return ground_place(settings_, kinetra::grid_cell_center(grid_cell_of(cell), settings_.cell));
}

float Ground::richness(kinetra::Vec2 point) const {
    const auto cell = cell_at(point);
    const auto found = state_.cells.find(cell);
    return found == state_.cells.end() ? own(cell).richness : found->second;
}

std::optional<std::size_t> Ground::choose(std::span<const kinetra::Vec2> places) {
    float total = 0;
    for (const auto place : places)
        total += richness(place);
    const auto ordinary = static_cast<float>(places.size());
    const float draw = kinetra::uniform_unit(state_.random);
    float left = draw * std::max(total, ordinary);
    std::optional<std::size_t> last;
    for (std::size_t index = 0; index < places.size(); ++index) {
        const float rich = richness(places[index]);
        if (left < rich)
            return index;
        left -= rich;
        if (rich > 0)
            last = index;
    }
    return total >= ordinary ? last : std::nullopt;
}

void Ground::change(Cell cell, float amount) {
    if (amount == 0)
        return;
    const float ordinary = own(cell).richness;
    const auto at = state_.cells.try_emplace(cell, ordinary).first;
    at->second = std::clamp(at->second + amount, 0.f, settings_.richest);
    if (at->second == ordinary)
        state_.cells.erase(at);
}

void Ground::enrich(kinetra::Vec2 point, float amount) {
    change(cell_at(point), amount);
}

void Ground::wear(kinetra::Vec2 point, float amount) {
    change(cell_at(point), -amount);
}

void Ground::smoke(kinetra::Vec2 kiln, float reach) {
    const kinetra::Vec2 side{reach, reach};
    const float half = settings_.cell / 2;
    const auto first = cell_at(kiln - side), last = cell_at(kiln + side);
    for (int column = first.first; column <= last.first; ++column)
        for (int row = first.second; row <= last.second; ++row) {
            const auto center = kinetra::grid_cell_center({.row = row, .column = column}, settings_.cell);
            const kinetra::Vec2 nearest{std::clamp(kiln.x, center.x - half, center.x + half),
                                        std::clamp(kiln.y, center.y - half, center.y + half)};
            if (kinetra::distance(nearest, kiln) < reach)
                change({column, row}, -second_ * settings_.smoke);
        }
}

void Ground::recover() {
    for (auto at = state_.cells.begin(); at != state_.cells.end();) {
        const auto place = own(at->first);
        auto &rich = at->second;
        rich = rich < place.richness ? std::min(place.richness, rich + second_ * place.recovery)
                                     : std::max(place.richness, rich - second_);
        at = rich == place.richness ? state_.cells.erase(at) : std::next(at);
    }
}

Ground::Survey Ground::survey() const {
    Survey found;
    for (const auto &[cell, rich] : state_.cells) {
        const float ordinary = own(cell).richness;
        found.worn += rich < ordinary ? 1u : 0u;
        found.fed += rich > ordinary ? 1u : 0u;
        found.poorest_changed = std::min(found.poorest_changed, rich);
    }
    return found;
}

float Ground::mean_richness(kinetra::Aabb area) const {
    return mean_richness(area, std::nullopt).value_or(richness(area.center()));
}

float Ground::mean_richness(Region region) const {
    auto area = region_place(region).area;
    if (region == Region::river)
        area = area.merged(region_place(Region::meadow).area);
    return mean_richness(area, region).value_or(std::numeric_limits<float>::quiet_NaN());
}

std::optional<float> Ground::mean_richness(kinetra::Aabb area, std::optional<Region> only) const {
    const auto first = kinetra::grid_cell(area.min, settings_.cell),
               last = kinetra::grid_cell(area.max, settings_.cell);
    double sum = 0;
    std::size_t cells = 0;
    for (int column = first.column; column <= last.column; ++column)
        for (int row = first.row; row <= last.row; ++row) {
            const auto center = kinetra::grid_cell_center({.row = row, .column = column}, settings_.cell);
            if (!area.overlaps({center, center}) || (only && ground_region(settings_, center) != only))
                continue;
            sum += static_cast<double>(richness(center));
            ++cells;
        }
    return cells > 0 ? std::optional(static_cast<float>(sum / static_cast<double>(cells))) : std::nullopt;
}

}
