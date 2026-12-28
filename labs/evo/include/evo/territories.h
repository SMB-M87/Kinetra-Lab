#pragma once

#include "evo/overlays.h"
#include "evo/world.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace evo {

inline constexpr float camp_influence = 1, camp_influence_reach = 26;
inline constexpr float grazer_influence = 0.35f, grazer_influence_reach = 14;
inline constexpr float least_influence = 0.12f;

struct TribeInfluence {
    std::uint8_t tribe{};
    Grid strength;
};
std::vector<TribeInfluence> tribe_influence(const World &world);

struct TerritoryPiece {
    static constexpr std::size_t most_corners = 6;
    std::array<kinetra::Vec2, most_corners> corners{};
    std::size_t count{};
    std::span<const kinetra::Vec2> outline() const { return std::span(corners).first(count); }
};

struct TribeTerritory {
    std::uint8_t tribe{};
    std::vector<kinetra::Aabb> whole;
    std::vector<TerritoryPiece> pieces;
    std::vector<std::pair<kinetra::Vec2, kinetra::Vec2>> border;
    kinetra::Vec2 heart;
};

struct Territories {
    std::vector<TribeInfluence> influence;
    std::vector<TribeTerritory> tribes;
    std::optional<std::uint8_t> holder(kinetra::Vec2 point) const;
};
Territories territories(const World &world);

}
