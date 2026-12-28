#include "evo/territories.h"

#include <algorithm>
#include <map>

namespace evo {
namespace {
using kinetra::Vec2;

constexpr float least_reach_cells = 1.5f;

struct Source {
    Vec2 at;
    std::uint8_t tribe{};
    float strength{}, reach{};
};

std::vector<Source> sources_of(const World &world) {
    std::vector<Source> sources;
    for (const auto &camp : world.camps())
        sources.push_back({camp.center, camp.tribe, camp_influence, camp_influence_reach});
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer)
            sources.push_back({creature.position, creature.tribe, grazer_influence, grazer_influence_reach});
    return sources;
}

void add(Grid &grid, const Source &source) {
    const float cell = grid.cell_size(), far = std::max(source.reach, least_reach_cells * cell);
    const Vec2 reach{far, far};
    const auto low = kinetra::grid_cell(source.at - reach, cell, grid.bounds().min),
               high = kinetra::grid_cell(source.at + reach, cell, grid.bounds().min);
    for (int row = std::max(low.row, 0); row <= std::min(high.row, grid.rows() - 1); ++row)
        for (int column = std::max(low.column, 0); column <= std::min(high.column, grid.columns() - 1);
             ++column) {
            const kinetra::GridCell at{.row = row, .column = column};
            const auto away = (grid.center(at) - source.at) / far;
            const float left = 1 - kinetra::dot(away, away);
            if (left > 0)
                grid.at(at) += source.strength * left * left;
        }
}

float rival_of(std::span<const TribeInfluence> influence, std::size_t own, std::size_t node) {
    float most = least_influence;
    for (std::size_t other = 0; other < influence.size(); ++other)
        if (other != own)
            most = std::max(most, influence[other].strength.values()[node]);
    return most;
}

bool holds(std::span<const TribeInfluence> influence, std::size_t own, std::size_t node) {
    const float strength = influence[own].strength.values()[node];
    if (strength < least_influence)
        return false;
    for (std::size_t other = 0; other < influence.size(); ++other)
        if (const float rival = influence[other].strength.values()[node];
            rival > strength || (rival == strength && other < own))
            return false;
    return true;
}

TribeTerritory land_of(std::span<const TribeInfluence> influence, std::size_t own) {
    const auto &grid = influence[own].strength;
    TribeTerritory land{.tribe = influence[own].tribe, .whole = {}, .pieces = {}, .border = {}, .heart = {}};
    std::vector<float> lead(grid.size());
    std::vector<bool> held(grid.size());
    float most = 0;
    for (std::size_t node = 0; node < grid.size(); ++node) {
        const float strength = grid.values()[node];
        lead[node] = strength - rival_of(influence, own, node);
        held[node] = holds(influence, own, node);
        if (held[node] && strength > most) {
            most = strength;
            land.heart = grid.center(grid.cell(node));
        }
    }
    const auto cross = [&](std::size_t from, std::size_t to) {
        const float gap = lead[from] - lead[to];
        const float share = gap == 0 ? 0.f : std::clamp(lead[from] / gap, 0.f, 1.f);
        return kinetra::lerp(grid.center(grid.cell(from)), grid.center(grid.cell(to)), share);
    };
    for (int row = 0; row + 1 < grid.rows(); ++row) {
        bool running = false;
        for (int column = 0; column + 1 < grid.columns(); ++column) {
            const std::array around{grid.index({row, column}), grid.index({row, column + 1}),
                                    grid.index({row + 1, column + 1}), grid.index({row + 1, column})};
            const auto inside = std::ranges::count_if(around, [&](std::size_t node) { return held[node]; });
            if (inside == 4) {
                const auto low = grid.center({row, column}), high = grid.center({row + 1, column + 1});
                if (running)
                    land.whole.back().max = high;
                else
                    land.whole.push_back({low, high});
                running = true;
                continue;
            }
            running = false;
            if (inside == 0)
                continue;
            TerritoryPiece piece;
            std::array<Vec2, 4> crossings;
            std::size_t crossed = 0;
            bool leaves_first = false;
            const auto corner = [&](Vec2 at) { piece.corners[piece.count++] = at; };
            for (std::size_t side = 0; side < around.size(); ++side) {
                const auto from = around[side], to = around[(side + 1) % around.size()];
                if (held[from])
                    corner(grid.center(grid.cell(from)));
                if (held[from] == held[to])
                    continue;
                if (crossed == 0)
                    leaves_first = held[from];
                crossings[crossed] = held[from] ? cross(from, to) : cross(to, from);
                corner(crossings[crossed++]);
            }
            if (crossed == around.size()) {
                float together = 0;
                for (const auto node : around)
                    together += lead[node];
                if (together <= 0) {
                    for (std::size_t own_corner = 0; own_corner < around.size(); ++own_corner) {
                        if (!held[around[own_corner]])
                            continue;
                        const auto before = crossings[(own_corner + 3) % 4], after = crossings[own_corner];
                        land.pieces.push_back(
                            {{before, grid.center(grid.cell(around[own_corner])), after}, 3});
                        land.border.emplace_back(before, after);
                    }
                    continue;
                }
            }
            for (std::size_t first = leaves_first ? 0 : 1; first < crossed; first += 2)
                land.border.emplace_back(crossings[first], crossings[(first + 1) % crossed]);
            land.pieces.push_back(piece);
        }
    }
    return land;
}
}

std::vector<TribeInfluence> tribe_influence(const World &world) {
    const auto sources = sources_of(world);
    if (sources.empty())
        return {};
    kinetra::Aabb area{sources.front().at, sources.front().at};
    for (const auto &source : sources)
        area = area.merged(kinetra::Aabb{source.at, source.at}.expanded({source.reach, source.reach}));
    const float cell = overlay_cell_for(area);
    const float margin = cell + std::max(0.f, least_reach_cells * cell - grazer_influence_reach);
    area = area.expanded({margin, margin});
    const auto empty = grid_over(area, area, cell);
    std::map<std::uint8_t, Grid> grids;
    for (const auto &source : sources)
        add(grids.try_emplace(source.tribe, empty).first->second, source);
    std::vector<TribeInfluence> influence;
    for (auto &[tribe, grid] : grids)
        influence.push_back({tribe, std::move(grid)});
    return influence;
}

std::optional<std::uint8_t> Territories::holder(kinetra::Vec2 point) const {
    if (influence.empty())
        return std::nullopt;
    const auto &grid = influence.front().strength;
    const auto at = grid.cell_of(point);
    if (!at)
        return std::nullopt;
    for (std::size_t own = 0; own < influence.size(); ++own)
        if (holds(influence, own, grid.index(*at)))
            return influence[own].tribe;
    return std::nullopt;
}

Territories territories(const World &world) {
    Territories found{.influence = tribe_influence(world), .tribes = {}};
    for (std::size_t own = 0; own < found.influence.size(); ++own)
        if (auto land = land_of(found.influence, own); !land.whole.empty() || !land.pieces.empty())
            found.tribes.push_back(std::move(land));
    return found;
}

}
