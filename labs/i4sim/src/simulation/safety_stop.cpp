#include "i4sim/simulation/detail/safety_stop.h"
#include "i4sim/simulation/detail/simulation_constants.h"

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
constexpr float safety_gap_mm = 0.05f;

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

struct PairCuts {
    const Goals &goals;
    const std::vector<Vec2> &moves;
    std::span<const std::vector<std::size_t>> pairs;
    float safety_gap, border_gap;
    bool receding_keeps{};

    Vec2 cut(const Surroundings &around, std::size_t i, Vec2 move, std::optional<std::size_t> &by) const {
        const auto &movers = goals.fleet.movers;
        const Vec2 center = movers[i].body.position, half = movers[i].body.half_extents;
        Vec2 result = move;
        std::array<std::optional<std::size_t>, 2> by_axis;
        const auto keep_clear = [&](Vec2 position, Vec2 extents, Vec2 other_move, float gap, std::size_t id) {
            const Vec2 offset = center - position, extent = half + extents, relative_move = move - other_move;
            const float reach = std::max(std::abs(relative_move.x), std::abs(relative_move.y)) + gap;
            if (std::abs(offset.x) - extent.x > reach || std::abs(offset.y) - extent.y > reach)
                return;
            const auto pair =
                box_pair_time_of_impact(center, position, move, other_move, extent, gap, FlushExit::at_touch);
            if (receding_keeps && pair.a != move) {
                const int axis = pair.a.x != move.x ? 0 : 1;
                const float apart = axis == 0 ? offset.x : offset.y;
                const bool receding = apart * (axis == 0 ? move.x : move.y) > 0,
                           other_receding = apart * (axis == 0 ? other_move.x : other_move.y) < 0;
                if (receding && !other_receding)
                    return;
                if (other_receding && !receding) {
                    const Vec2 end = position + other_move;
                    const auto behind =
                        box_pair_time_of_impact(center, end, move, {}, extent, gap, FlushExit::at_touch);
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
        if (result != move)
            by = by_axis[std::abs(move.x - result.x) >= std::abs(move.y - result.y) ? 0 : 1];
        return result;
    }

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
}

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
    PairCuts cuts{goals, planned_, pairs_, goals.motion.scaled(safety_gap_mm),
                  goals.motion.scaled(border_gap_mm)};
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
    cuts.receding_keeps = true;
    for (int rounds = 0; rounds < most_pair_rounds; ++rounds) {
        cut_all();
        if (changed_.empty())
            break;
        std::swap(planned_, next_);
    }
    cuts.receding_keeps = false;
    for (int rounds = 0; rounds < most_pair_rounds; ++rounds) {
        cut_all();
        if (changed_.empty())
            return;
        std::swap(planned_, next_);
    }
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
    if (!safety_stop_on(goals.motion.settings))
        return;
    step.safety_stopped = true;
    const std::size_t i = step.mover;
    auto &m = goals.fleet.movers[i];
    auto &tracking = goals.fleet.progress[i];
    if (i >= has_plan_.size() || !has_plan_[i])
        return;
    const std::optional<std::size_t> blocker = planned_by_[i];
    const Vec2 wanted = m.body.velocity + tracking.carry;
    const auto move = planned_[i];
    if (length(wanted - move) > goals.motion.negligible_cut) {
        if (stopped_until_.size() < goals.fleet.movers.size())
            stopped_until_.resize(goals.fleet.movers.size());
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
        if (blocker && *blocker >= goals.fleet.movers.size())
            ++border_stop_ticks_;
        if (step.infeasible)
            ++infeasible_stop_ticks_;
    } else if (move != wanted) {
        ++negligible_cuts_;
    }
    if (move != wanted)
        ++cuts_;
    if (move != wanted) {
        m.body.velocity = move;
        tracking.carry = {};
    }
}
}
