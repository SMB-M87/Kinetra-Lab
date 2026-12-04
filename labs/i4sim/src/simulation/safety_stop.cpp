#include "i4sim/simulation/detail/safety_stop.h"

#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <utility>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// The constants below are in millimeters at length scale 1 (`PerTickSettings::scaled`).
/// SAFETY STOP keeps a mover this far, in millimeters, from every neighbor: more than the
/// rounding of a position on the largest floor, so a stopped pair never counts as touching.
constexpr float safety_gap_mm = 0.05f;
/// The same for a border, which a mover may touch, as at a parking place against a wall, but
/// not cross: twice the rounding of a position on the largest floor. Sized as a rounding guard,
/// it acts as a model threshold, so it stays in millimeters with relative rounding guards
/// (`NumericsSettings::relative_guards`, #244 step 4): derived from the coordinates, as
/// half a float epsilon of them, it changes results beyond rounding, Improved's products per
/// hour on 4320x2400 by -4 % [-7, -1] over ten seeds, where with it absolute every other guard
/// relative leaves Improved's runs on 4320x2400 and 8640x4800 bit for bit as they were.
constexpr float border_gap_mm = 0.001f;
/// Distance in millimeters within which a box counts as flush with an obstacle on one axis
/// although rounding put it slightly inside: it slides along without a stop (the `flush` of
/// `kinetra::clear_box_move`). With relative rounding guards Kinetra derives it instead.
constexpr float flush_mm = 0.001f;

/// When a box that rounding put a hair inside an obstacle on one axis counts as leaving it on
/// that axis: with `NumericsSettings::flush_exit_at_touch` once it is out to touching, so that it
/// cannot move into the obstacle on the other axis meanwhile; otherwise as soon as it moves away,
/// as before.
FlushExit flush_exit(const Goals &goals) {
    return goals.motion.settings.numerics.flush_exit_at_touch ? FlushExit::at_touch : FlushExit::moving_away;
}

/// The part of `move` that mover `i` can travel this tick without coming closer than
/// `safety_gap_mm` to a neighbor, as it stands now, or a border. Sets `blocker` to the
/// neighbor, or `movers + border index` for a border, that shortened it.
Vec2 safe_move(const Goals &goals, std::size_t i, Vec2 move, const Surroundings &around,
               std::optional<std::size_t> &blocker) {
    const auto &movers = goals.fleet.movers;
    // Movers are unrotated boxes, so a box is its position and half extents.
    const Vec2 center = movers[i].body.position, half = movers[i].body.half_extents;
    const auto borders = goals.floor.borders();
    const float safety_gap = goals.motion.scaled(safety_gap_mm),
                border_gap = goals.motion.scaled(border_gap_mm), flush = goals.motion.scaled(flush_mm);
    const bool relative = goals.motion.relative_guards();
    const auto leave = flush_exit(goals);
    // An obstacle farther than the move and the gap on either axis cannot be reached in this
    // tick; most are, so the test skips them first.
    const float reach = std::max(std::abs(move.x), std::abs(move.y)) + safety_gap;
    // Each obstacle cuts the move or a component of it. A cut can turn the move toward an
    // obstacle tested before, so the tests repeat until nothing changes, and a move still
    // changing after a few rounds becomes no move, which is always safe.
    auto clip = [&](Vec2 wanted, std::optional<std::size_t> &by) {
        for (int round = 0; round < 4; ++round) {
            bool changed = false;
            auto keep_clear = [&](Vec2 position, Vec2 extents, std::size_t id, float gap) {
                const Vec2 offset = center - position, extent = half + extents;
                if (std::abs(offset.x) - extent.x > reach || std::abs(offset.y) - extent.y > reach)
                    return;
                // With relative rounding guards Kinetra derives the flush from both centers and
                // the extent.
                const auto next = relative ? clear_box_move(center, position, wanted, extent, gap, leave)
                                           : clear_box_move(offset, wanted, extent, gap, flush, leave);
                if (next != wanted) {
                    wanted = next;
                    by = id;
                    changed = true;
                }
            };
            // Every neighbor where it stands now: those that moved this tick at their new place.
            for (const auto id : around.neighbor_ids)
                keep_clear(movers[id].body.position, movers[id].body.half_extents, id, safety_gap);
            for (const auto id : around.border_ids) {
                const auto &edge = borders[id];
                keep_clear((edge.start + edge.end) / 2,
                           {std::abs(edge.end.x - edge.start.x) / 2, std::abs(edge.end.y - edge.start.y) / 2},
                           movers.size() + id, border_gap);
            }
            if (!changed)
                return wanted;
        }
        return Vec2{};
    };
    const auto whole = clip(move, blocker);
    if (whole == move)
        return move;
    // Where a corner meets the move on both axes at once, which axis to cut is a guess that
    // can stop a mover that one axis alone would take past: of the cut move and the move along
    // each axis, the one that goes farthest in the wanted direction wins.
    auto best = whole;
    for (const Vec2 along : {Vec2{move.x, 0}, Vec2{0, move.y}}) {
        std::optional<std::size_t> by;
        const auto candidate = clip(along, by);
        if (dot(candidate, move) > dot(best, move)) {
            best = candidate;
            if (by)
                blocker = by;
        }
    }
    return best;
}
/// Shortens `move` to `cut` on each axis where `cut`, a share of `move` in [0, 1] from
/// kinetra::box_pair_time_of_impact(), is shorter: a mover cut by several pairs keeps the
/// smallest share per axis. Sets that axis's entry of `by` to `blocker` where it shortened it.
void shorten(Vec2 &move, Vec2 cut, std::size_t blocker, std::array<std::optional<std::size_t>, 2> &by) {
    if (std::abs(cut.x) < std::abs(move.x)) {
        move.x = cut.x;
        by[0] = blocker;
    }
    if (std::abs(cut.y) < std::abs(move.y)) {
        move.y = cut.y;
        by[1] = blocker;
    }
}

/// The cuts of one round of SafetyStop::plan(), on the last round's moves.
struct PairCuts {
    const Goals &goals;
    /// The last round's move of every mover; a mover that does not step this tick has none. A
    /// reference to the vector, which plan() swaps with the round's result, not to its storage.
    const std::vector<Vec2> &moves;
    /// Per mover that steps, every mover it pairs with: its neighbors, and every mover that
    /// steps and has it as a neighbor.
    std::span<const std::vector<std::size_t>> pairs;
    float safety_gap, border_gap, flush;
    bool relative;
    /// When a box a hair inside on one axis counts as leaving it (`flush_exit()`).
    FlushExit leave;
    /// Whether a mover that moves away from its partner on the axis of impact keeps its move,
    /// while the partner closing in on it is cut against where it ends the step
    /// (`NumericsSettings::receding_keeps_move`). plan() turns it off for its last rounds.
    bool receding_keeps{};

    /// Mover `i`'s `move` cut by every pair it is in, each partner moving by its last round's
    /// move, and by every border within reach as a fixed box: the smallest share per axis. Where
    /// it cuts, `by` names what cut the axis the move lost the most on.
    Vec2 cut(const Surroundings &around, std::size_t i, Vec2 move, std::optional<std::size_t> &by) const {
        const auto &movers = goals.fleet.movers;
        const Vec2 center = movers[i].body.position, half = movers[i].body.half_extents;
        Vec2 result = move;
        std::array<std::optional<std::size_t>, 2> by_axis;
        const auto keep_clear = [&](Vec2 position, Vec2 extents, Vec2 other_move, float gap, std::size_t id) {
            const Vec2 offset = center - position, extent = half + extents, relative_move = move - other_move;
            // A pair farther apart than its relative move and the gap on either axis cannot meet in
            // this tick; most are, so the test skips them first.
            const float reach = std::max(std::abs(relative_move.x), std::abs(relative_move.y)) + gap;
            if (std::abs(offset.x) - extent.x > reach || std::abs(offset.y) - extent.y > reach)
                return;
            // With relative rounding guards Kinetra derives the flush from both centers and the
            // extent.
            const auto pair =
                relative ? box_pair_time_of_impact(center, position, move, other_move, extent, gap, leave)
                         : box_pair_time_of_impact(offset, move, other_move, extent, gap, flush, leave);
            if (receding_keeps && pair.a != move) {
                // The pair cut stops a leader that a faster follower closes in on, though it moves
                // away. Along the axis of impact the gap changes linearly in the step, so the
                // follower stopped short of where the leader ends the step never comes closer on
                // that axis; the last rounds check the pair as a whole.
                const int axis = pair.a.x != move.x ? 0 : 1;
                const float apart = axis == 0 ? offset.x : offset.y;
                const bool receding = apart * (axis == 0 ? move.x : move.y) > 0,
                           other_receding = apart * (axis == 0 ? other_move.x : other_move.y) < 0;
                if (receding && !other_receding)
                    return;
                if (other_receding && !receding) {
                    const Vec2 end = position + other_move;
                    const auto behind =
                        relative ? box_pair_time_of_impact(center, end, move, {}, extent, gap, leave)
                                 : box_pair_time_of_impact(center - end, move, {}, extent, gap, flush, leave);
                    shorten(result, behind.a, id, by_axis);
                    return;
                }
            }
            shorten(result, pair.a, id, by_axis);
        };
        for (const auto j : pairs[i])
            keep_clear(movers[j].body.position, movers[j].body.half_extents, moves[j], safety_gap, j);
        const auto borders = goals.floor.borders();
        for (const auto id : around.border_ids) {
            const auto &edge = borders[id];
            keep_clear((edge.start + edge.end) / 2,
                       {std::abs(edge.end.x - edge.start.x) / 2, std::abs(edge.end.y - edge.start.y) / 2}, {},
                       border_gap, movers.size() + id);
        }
        // What stopped the mover is what cut the axis it lost the most on, not a hair on the other,
        // as a wall that a sliding mover steers a hair into.
        if (result != move)
            by = by_axis[std::abs(move.x - result.x) >= std::abs(move.y - result.y) ? 0 : 1];
        return result;
    }

    /// Mover `i`'s move of the next round: its last move cut. Where that cuts it, the corner rule
    /// of safe_move() applies: a cut on one axis can come only from the component on the other,
    /// which another obstacle cuts away, as for a mover flush against a wall that steers a hair
    /// into it toward the corner of the next border. Of the cut move and the move along each axis
    /// alone, each cut, the one that goes farthest in the last move's direction wins.
    Vec2 next(const Surroundings &around, std::size_t i, std::optional<std::size_t> &by) const {
        const Vec2 move = moves[i];
        auto best = cut(around, i, move, by);
        if (best == move)
            return move;
        for (const Vec2 along : {Vec2{move.x, 0}, Vec2{0, move.y}}) {
            if (along == move)
                continue;
            std::optional<std::size_t> along_by;
            const auto candidate = cut(around, i, along, along_by);
            if (dot(candidate, move) > dot(best, move)) {
                best = candidate;
                if (along_by)
                    by = along_by;
            }
        }
        return best;
    }
};
} // namespace

void SafetyStop::plan(MotionTick &tick, std::span<const MoverStep> steps) {
    const auto &goals = tick.goals;
    const auto &movers = goals.fleet.movers;
    const std::size_t n = movers.size();
    planned_.assign(n, Vec2{});
    planned_by_.assign(n, std::nullopt);
    has_plan_.assign(n, false);
    pairs_.resize(n);
    for (const auto &step : steps) {
        planned_[step.mover] = movers[step.mover].body.velocity + goals.fleet.progress[step.mover].carry;
        has_plan_[step.mover] = true;
        pairs_[step.mover].clear();
    }
    // Every pair is cut from both sides, also where one mover's neighbors leave the other out:
    // each round then ends with both movers of every pair at their shared time of impact.
    for (const auto &step : steps)
        for (const auto j : step.around->neighbor_ids) {
            pairs_[step.mover].push_back(j);
            if (has_plan_[j])
                pairs_[j].push_back(step.mover);
        }
    for (const auto &step : steps) {
        auto &pairs = pairs_[step.mover];
        std::sort(pairs.begin(), pairs.end());
        pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    }
    PairCuts cuts{goals,
                  planned_,
                  pairs_,
                  goals.motion.scaled(safety_gap_mm),
                  goals.motion.scaled(border_gap_mm),
                  goals.motion.scaled(flush_mm),
                  goals.motion.relative_guards(),
                  flush_exit(goals)};
    // Each round reads only the last round's moves, so no mover order decides, and every move
    // only shrinks. The pair cut is a fixed point (kinetra::box_pair_time_of_impact()), so a round
    // that changes nothing ends with every pair and every border clear.
    const auto cut_all = [&] {
        next_ = planned_;
        changed_.clear();
        for (const auto &step : steps) {
            const std::size_t i = step.mover;
            next_[i] = cuts.next(*step.around, i, planned_by_[i]);
            if (next_[i] != planned_[i])
                changed_.push_back(i);
        }
    };
    // With a receding mover keeping its move, rounds first cut only the movers that close in;
    // the rounds after them check every pair as a whole, which keeps the guarantee.
    if (goals.motion.settings.numerics.receding_keeps_move) {
        cuts.receding_keeps = true;
        for (int rounds = 0; rounds < most_pair_rounds; ++rounds) {
            cut_all();
            if (changed_.empty())
                break;
            std::swap(planned_, next_);
        }
        cuts.receding_keeps = false;
    }
    for (int rounds = 0; rounds < most_pair_rounds; ++rounds) {
        cut_all();
        if (changed_.empty())
            return;
        std::swap(planned_, next_);
    }
    // A mover still changing stands, and so does every mover that then would be cut, until none
    // would: a mover without a move cuts nothing of its own, so this ends, at the latest with
    // every mover standing, which is clear from a clear start.
    while (true) {
        cut_all();
        if (changed_.empty())
            return;
        for (const auto id : changed_)
            planned_[id] = {};
    }
}

void SafetyStop::run(MoverStep &step) {
    auto &goals = step.tick.goals;
    if (!goals.motion.settings.safety_stop)
        return;
    step.safety_stopped = true;
    const std::size_t i = step.mover;
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    std::optional<std::size_t> blocker;
    // The move as the mover makes it next, with what earlier moves left over.
    const Vec2 wanted = m.body.velocity + tracking.carry;
    const bool planned =
        goals.motion.settings.numerics.pair_time_of_impact && i < has_plan_.size() && has_plan_[i];
    if (planned)
        blocker = planned_by_[i];
    const auto move = planned ? planned_[i] : safe_move(goals, i, wanted, *step.around, blocker);
    if (length(wanted - move) > goals.motion.negligible_cut) {
        if (stopped_until_.size() < goals.fleet.movers.size())
            stopped_until_.resize(goals.fleet.movers.size());
        // A stop that went on in the last tick continues; one after a free tick starts.
        if (stopped_until_[i] != goals.tick) {
            ++stops_;
            if (goals.log.recording()) {
                SimulationEvent event{.tick = goals.tick, .kind = EventKind::safety_stop};
                const auto movers = goals.fleet.movers.size();
                event.border = blocker && *blocker >= movers;
                event.movers = {i, blocker ? (event.border ? *blocker - movers : *blocker) : i};
                goals.log.add(event);
            }
        }
        stopped_until_[i] = goals.tick + 1;
        ++stop_ticks_;
    } else if (move != wanted) {
        ++negligible_cuts_;
    }
    if (move != wanted)
        ++cuts_;
    // The mover brakes at once, harder than its force allows, as a safety stop does. The
    // cut move is the whole move: nothing is left over for the next one.
    if (move != wanted) {
        m.body.velocity = move;
        tracking.carry = {};
    }
}
} // namespace i4sim::detail
