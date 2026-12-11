#pragma once

/// What the overlays of the debug menu show (#629), as plain data the logic computes: grids of
/// square cells over a world area (food, the light of fires, the smoke of kilns, the tribes'
/// territory over the last minute), who hears whom, and each creature's energy. Headless, so it
/// is tested without a window; the presentation only colors it.

#include "evo/world.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace evo {

/// The side, in world units, of an overlay's smallest cell; a grid's cells are a whole
/// multiple of it (overlay_cell_for()).
inline constexpr float overlay_cell = 4;
/// The most cells a grid of overlay_cell_for() holds, so a far zoom on the open world stays cheap.
inline constexpr std::size_t overlay_cell_limit = 4096;

/// Which overlays the debug menu's OVERLAYS rows switch on.
struct OverlayChoice {
    bool territory{}, food{}, light{}, smoke{}, hearing{}, energy{};
    bool any() const { return territory || food || light || smoke || hearing || energy; }
};

/// Square cells over a world area, a value each, row by row from the lowest row (Y upward) and
/// column by column from the left.
struct Grid {
    /// The lower left corner of cell (0, 0): a whole multiple of `cell` on both axes.
    kinetra::Vec2 corner;
    float cell{overlay_cell};
    int columns{}, rows{};
    std::vector<float> values;

    float at(int column, int row) const {
        return values[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) +
                      static_cast<std::size_t>(column)];
    }
    /// The world rectangle of cell (`column`, `row`).
    kinetra::Aabb box(int column, int row) const;
    /// The cell holding `point`, or -1 when it lies outside the grid.
    std::ptrdiff_t index_of(kinetra::Vec2 point) const;
    /// The largest value, zero for an empty grid.
    float largest() const;
};

/// A grid of zeros with cells of side `cell` covering `area` within `bounds`, its corner on a
/// whole multiple of `cell`; empty (no cells) when they do not overlap or `cell` is not positive.
Grid grid_over(kinetra::Aabb area, kinetra::Aabb bounds, float cell);

/// The side of the cells for a grid over `area`: overlay_cell doubled until the grid holds at
/// most overlay_cell_limit cells.
float overlay_cell_for(kinetra::Aabb area);

/// The pieces of food lying in each cell of a grid over `area` within the world, cells of `cell`.
Grid food_grid(const World &world, kinetra::Aabb area, float cell);
/// 1 in each cell whose center lies in the light of a burning fire (World::lit()), 0 elsewhere.
Grid light_grid(const World &world, kinetra::Aabb area, float cell);
/// 1 in each cell whose center lies in the smoke of a working kiln (World::smoky()), 0 elsewhere.
Grid smoke_grid(const World &world, kinetra::Aabb area, float cell);

/// A call one creature heard at its last decision: where the listener and the caller stand.
struct HeardCall {
    kinetra::Vec2 listener, caller;
    /// The caller's tribe.
    std::uint8_t tribe{};
};
/// Every living creature whose last decision heard a living caller (Creature::heard_from), in
/// the order of World::creatures().
std::vector<HeardCall> heard_calls(const World &world);

/// `creature`'s energy as a share of what it can store (WorldSettings::energy_limit), in [0, 1].
float energy_share(const Creature &creature, const WorldSettings &settings);

/// The cells of a tribe's territory: per cell, its tribe and how fresh its last visit is.
struct TerritoryGrid {
    /// 1 where a grazer stood this tick, falling to 0 a minute (Territory::memory_seconds) later;
    /// 0 where none stood in the last minute.
    Grid freshness;
    /// The tribe of the grazer that stood last in each cell, beside `freshness`.
    std::vector<std::uint8_t> tribes;
    /// The tribes with at least one fresh cell, each once, in rising order.
    std::vector<std::uint8_t> shown;
};

/// Who was where in the last minute: every grazer marks the overlay_cell cell it stands in with
/// its tribe and the time. Call observe() after every tick; a later grazer's mark replaces an
/// earlier one in its cell. Marks older than a minute are forgotten.
class Territory {
  public:
    /// How long a mark is remembered, in simulated seconds.
    static constexpr double memory_seconds = 60;

    /// Marks the cell of every living grazer of `world` as it stands.
    void observe(const World &world);
    /// The territory over `area` within the world's bounds, in cells of `cell` (a whole multiple
    /// of overlay_cell): per cell the freshest mark inside it.
    TerritoryGrid grid(const World &world, kinetra::Aabb area, float cell) const;
    /// Forgets every mark, as for a world started again.
    void clear();
    /// The cells marked within the last minute.
    std::size_t marks() const { return marks_.size(); }

  private:
    struct Mark {
        double seconds{};
        std::uint8_t tribe{};
    };
    std::unordered_map<std::uint64_t, Mark> marks_;
    /// The world's seconds when marks older than a minute were last forgotten.
    double pruned_at_{};
};

} // namespace evo
