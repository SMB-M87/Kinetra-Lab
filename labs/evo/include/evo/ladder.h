#pragma once
// The ladder of one line (direction D, SMB-M87/Kinetra-Lab#945, #1032): the steps a line
// reaches, each at its first sign, as tools/evo_observe/pace.py reads them from a run's logs.

#include "evo/world.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace evo {

/// A step of the ladder, in the order a line climbs it.
enum class Rung : std::uint8_t { child, camp, fire, hut, field };
inline constexpr std::size_t rung_count = 5;
/// Every rung, in order.
inline constexpr std::array<Rung, rung_count> all_rungs{Rung::child, Rung::camp, Rung::fire, Rung::hut,
                                                        Rung::field};

/// The rung's name as the window shows it: CHILD, CAMP, FIRE, HUT, FIELD.
std::string_view rung_name(Rung rung);

/// The rung whose first sign `event` is, if any: a camp founded is CAMP, a fire lit FIRE, a hut
/// raised (EventKind::built of Craft::building) HUT and a field laid out (of Craft::farming)
/// FIELD. Every other event, a cart or a kiln too, is no rung.
std::optional<Rung> rung_of(const Event &event);

/// When a line reached a rung: the world's tick then, and the highest generation born by then.
struct Reached {
    std::uint64_t tick{};
    std::uint32_t generation{};
    bool operator==(const Reached &) const = default;
};

/// The rungs a world's line has reached, read after each tick (observe()). CHILD is the first
/// birth in the world, the rest the first chronicle event of their rung (rung_of()); a rung,
/// once reached, keeps its tick and generation. Meant for a world of one line, where every
/// creature is of that line: a world of many tribes gives the first of any tribe.
class Ladder {
  public:
    /// Reads the world after a tick: the births and the chronicle since the last call. Call it
    /// after every tick, so a rung's tick is the tick it happened in. A world that went back in
    /// ticks (a restart) starts the ladder over.
    void observe(const World &world);
    /// When the line reached `rung`, or none yet.
    const std::optional<Reached> &reached(Rung rung) const {
        return reached_[static_cast<std::size_t>(rung)];
    }
    /// The first rung not reached yet, or none when all are.
    std::optional<Rung> next() const;
    /// Forgets every rung, for a world that starts again.
    void clear() { *this = {}; }

  private:
    std::array<std::optional<Reached>, rung_count> reached_{};
    std::size_t chronicle_read_{};
    std::uint64_t tick_{};
    std::uint32_t front_{};
};

} // namespace evo
