#pragma once

#include "evo/world.h"

#include <kinetra/simulation/cell_grid.h>
#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace evo {

inline constexpr float overlay_cell = 4;
inline constexpr std::size_t overlay_cell_limit = 4096;

struct OverlayChoice {
    bool territory{}, food{}, light{}, smoke{}, hearing{}, energy{};
    bool any() const { return territory || food || light || smoke || hearing || energy; }
};

using Grid = kinetra::CellGrid<float>;

Grid grid_over(kinetra::Aabb area, kinetra::Aabb bounds, float cell);

float largest(const Grid &grid);

float overlay_cell_for(kinetra::Aabb area);

Grid food_grid(const World &world, kinetra::Aabb area, float cell);
Grid light_grid(const World &world, kinetra::Aabb area, float cell);
Grid smoke_grid(const World &world, kinetra::Aabb area, float cell);

struct HeardCall {
    kinetra::Vec2 listener, caller;
    std::uint8_t tribe{};
    std::uint32_t listener_id{}, caller_id{};
};
std::vector<HeardCall> heard_calls(const World &world);

float energy_share(const Creature &creature, const WorldSettings &settings);

struct TerritoryGrid {
    Grid freshness;
    kinetra::CellGrid<std::uint8_t> tribes;
    std::vector<std::uint8_t> shown;
};

class Territory {
  public:
    static constexpr double memory_seconds = 60;

    void observe(const World &world);
    TerritoryGrid grid(const World &world, kinetra::Aabb area, float cell) const;
    void clear();
    std::size_t marks() const { return marks_.size(); }

  private:
    struct Mark {
        double seconds{};
        std::uint8_t tribe{};
    };
    std::unordered_map<std::uint64_t, Mark> marks_;
    double pruned_at_{};
};

}
