#pragma once

#include <array>
#include <cstdint>
#include <random>

namespace evo {

/// A grazer works, with tools or at settling, while it holds at least this share of the
/// energy it was born with; below it, it goes back to looking for food.
inline constexpr float work_energy_share = .65f;

/// What a grazer carries: two stones make one wedge, which takes both carry slots.
enum class Materials { empty, one_stone, two_stones, wedge };

/// The two work sites in the rift, indexed in the order World::work_sites() exposes them.
enum class WedgeSite : std::uint8_t { gate, wall };

/// An individual's memory of whether a wedge made progress at each site.
class WedgeMemory {
  public:
    /// Picks a site from equally valued choices uniformly. A preference still leaves
    /// room for exploration. All draws come from `random`.
    WedgeSite choose(std::mt19937 &random) const;
    /// Updates the chosen site's estimate after a placement, with `rate` in [0, 1].
    void observe(WedgeSite site, bool advanced, float rate);

    /// A memory that holds `values`, as values() of another gave them.
    static WedgeMemory of(std::array<float, 2> values) {
        WedgeMemory memory;
        memory.value_ = values;
        return memory;
    }
    /// The estimate per site, indexed by WedgeSite: what a stored world keeps of a memory.
    const std::array<float, 2> &values() const { return value_; }

  private:
    std::array<float, 2> value_{};
};

/// A creature's carried materials, destination while carrying a wedge, and learned site preferences.
struct Crafting {
    Materials materials{Materials::empty};
    WedgeSite destination{WedgeSite::gate};
    WedgeMemory memory;
    /// Simulated time in seconds when a retrieved wedge can be placed again.
    double ready_at{};
};

} // namespace evo
