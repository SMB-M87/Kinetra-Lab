#pragma once
#include "i4sim/simulation/detail/motion_tick.h"

#include <cstddef>
#include <cstdint>
#include <kinetra/simulation/state_text.h>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
/// The rounds in which SafetyStop::plan() cuts the moves of a tick until none changes, at most.
/// A cut travels one pair per round, so a queue of movers that all cut needs about as many rounds
/// as it is long; a mover still changing after the last round gets no move, which is always safe.
inline constexpr int most_pair_rounds = 16;

/// SAFETY STOP, a step of a mover's move in a motion tick: after every mover took its new
/// velocity and before any moves, plan() cuts every move at once at the time of impact of each
/// pair, so that no mover comes closer than a small gap to a neighbor or crosses a border, and
/// run() applies the cut.
///
/// The mover brakes at once, harder than its force allows, and may slide along what it
/// stopped short of. `safety_stop_on()` of the settings is its switch: with it off the
/// step does nothing and says so (`MoverStep::safety_stopped` stays false). It keeps the
/// counters of the run and, per mover, when it last stopped it, so a stop that goes on over
/// consecutive ticks counts once.
class SafetyStop {
  public:
    /// Applies plan()'s cut to mover `step.mover`'s move of this tick, its velocity and the
    /// leftover of its earlier moves; a mover plan() did not see moves uncut. Counts every cut, one of
    /// more than `PerTickSettings::negligible_cut` also as a stop tick, and logs a
    /// `safety_stop` event when a stop starts.
    void run(MoverStep &step);
    /// Before any mover of `steps` moves: the cut
    /// move of every one at once, from the positions at the start of the tick and every mover's
    /// wanted move, its velocity plus the leftover of earlier moves. Each pair of a mover and a
    /// neighbor is cut at the time of impact of its relative move (`kinetra::box_pair_time_of_impact`),
    /// both movers, and each border as a fixed box; a mover combines its cuts by the smallest
    /// share per axis, and where that cuts it, takes the farthest of that and its move along each
    /// axis alone, each cut so (the corner rule). A mover that moves away from its partner on the
    /// axis of impact keeps its move, and the partner closing in is cut against where it ends the
    /// step; rounds that cut every pair whole follow. That repeats in rounds, each on the last
    /// round's moves, until no move changes, which leaves every pair clear and no mover order
    /// deciding anything. A box that rounding put a hair inside another on one axis counts as
    /// leaving it only once it is out to touching (`kinetra::FlushExit::at_touch`). A mover still
    /// changing after `most_pair_rounds` gets no move, as does every mover that then would not
    /// be clear of it. A mover that does not step in this tick stands. The run() of each step
    /// then applies its cut; the steps' surroundings (`MoverStep::around`) must still be valid.
    void plan(MotionTick &tick, std::span<const MoverStep> steps);

    /// Stops that started, over the whole run: a mover stopped in consecutive ticks counts
    /// once; each stop is a tick in which steering would have let it touch.
    std::uint64_t stops() const { return stops_; }
    /// Ticks summed over every mover that the safety stop shortened.
    std::uint64_t stop_ticks() const { return stop_ticks_; }
    /// Every cut, over the whole run: mover-ticks in which the safety stop shortened the move
    /// by any amount, also by `PerTickSettings::negligible_cut` or less, which `stops()` and
    /// `stop_ticks()` leave out. Each is a tick in which steering would have let the mover
    /// touch, or come closer than the gap. `cuts() - negligible_cuts() == stop_ticks()`.
    std::uint64_t cuts() const { return cuts_; }
    /// The cuts of at most `PerTickSettings::negligible_cut`: a mover flush with its neighbor
    /// or a border, which rounding puts a hair inside the gap.
    std::uint64_t negligible_cuts() const { return negligible_cuts_; }
    /// Of the stop ticks, those that a border cut, where the move lost the most to a border
    /// (the rest a neighbor cut, or the last rounds stood still: a pair), and those that
    /// followed a solve of the mover's reciprocal avoidance that was infeasible in the same tick
    /// (`MoverStep::infeasible`), whatever cut them: the causes of #245's baseline.
    std::uint64_t border_stop_ticks() const { return border_stop_ticks_; }
    std::uint64_t infeasible_stop_ticks() const { return infeasible_stop_ticks_; }

    /// What changes while it runs, as lines of state text (kinetra/simulation/state_text.h), and
    /// back into one built from the same blueprint and settings (Simulation::store()).
    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::uint64_t stops_{}, stop_ticks_{}, cuts_{}, negligible_cuts_{};
    std::uint64_t border_stop_ticks_{}, infeasible_stop_ticks_{};
    /// Per mover, the last tick in which the safety stop shortened its move, plus one; zero
    /// before the first.
    std::vector<std::uint64_t> stopped_until_;
    /// From plan(), by mover index: the cut move, what last shortened it (a neighbor, or the
    /// fleet's size plus a border index), and whether plan() cut it in this tick. `pairs_` holds
    /// each stepping mover's partners, `next_` and `changed_` a round's results; all kept from tick
    /// to tick for their storage.
    std::vector<Vec2> planned_, next_;
    std::vector<std::optional<std::size_t>> planned_by_;
    std::vector<bool> has_plan_;
    std::vector<std::vector<std::size_t>> pairs_;
    std::vector<std::size_t> changed_;
};
} // namespace i4sim::detail
