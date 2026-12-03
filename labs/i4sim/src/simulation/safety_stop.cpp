#include "i4sim/simulation/detail/safety_stop.h"

#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <cmath>
#include <optional>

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
                const auto next = relative ? clear_box_move(center, position, wanted, extent, gap)
                                           : clear_box_move(offset, wanted, extent, gap, flush);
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
} // namespace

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
    const auto move = safe_move(goals, i, wanted, *step.around, blocker);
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
