#include "i4sim/simulation/detail/neighbor_query.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>

namespace i4sim::detail {
using namespace kinetra;

void SnapshotBodies::run(MotionTick &tick) {
    const auto &fleet = tick.goals.fleet;
    auto &snapshot = bodies_;
    auto &boxes = boxes_;
    snapshot.resize(fleet.movers.size());
    boxes.clear();
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        const auto &m = fleet.movers[i];
        auto &body = snapshot[i];
        assign_body(body, m.body);
        if (m.operator_held || !m.moving()) {
            body.motion = Motion::fixed;
            body.velocity = {};
        } else if (tick.holds_right_of_way(i)) {
            // The others stop counting on it to make room: Reciprocal's agents take the whole
            // avoidance instead of half, and Improved's steering avoids it as a standing body.
            // It still avoids them itself.
            body.motion = Motion::fixed;
        }
        boxes.push_back(boxes_of_.of(i, m.body));
    }
    // The floor, and so its cell size, belongs to the simulation; the check keeps the index
    // right should a step ever move to another floor.
    const float cell = std::max(tick.goals.floor.cell_size().x, tick.goals.floor.cell_size().y);
    if (!index_ || index_cell_ != cell) {
        index_.emplace(cell);
        index_cell_ = cell;
    }
    index_->rebuild(boxes);
    tick.snapshot = snapshot;
    tick.boxes = boxes;
    tick.index = &*index_;
}

void NeighborQuery::begin_tick(std::size_t movers) {
    ++tick_;
    valid_.resize(movers);
    valid_in_.resize(movers);
    around_.resize(movers);
}

void NeighborQuery::run(MoverStep &step) {
    const auto &goals = step.tick.goals;
    const std::size_t i = step.mover;
    const auto snapshot = step.tick.snapshot;
    const auto &index = *step.tick.index;
    auto &around = around_[i];
    auto &ids = ids_;
    const auto &fleet = goals.fleet;
    const auto &motion = goals.motion;
    const auto &m = fleet.movers[i];
    around.neighbors.clear();
    around.neighbor_ids.clear();
    around.neighbor_goals.clear();
    around.agents.clear();
    around.edges.clear();
    around.border_ids.clear();
    const float reach =
        length(m.body.half_extents) + goals.floor.mover_max_extent() * 2 + 2 * motion.speed * motion.horizon;
    around.reach = reach;
    index.query({m.body.position - Vec2{reach, reach}, m.body.position + Vec2{reach, reach}}, ids);
    for (auto id : ids)
        if (id != i) {
            // Validated once a tick, the neighbors need no validation in steering. From tick to
            // tick a body changes in its motion only, which is then all assign_valid() checks.
            auto &valid = valid_[id];
            if (valid_in_[id] != tick_) {
                assign_valid(valid, snapshot[id]);
                valid_in_[id] = tick_;
            }
            around.neighbors.push_back(valid);
            around.neighbor_ids.push_back(id);
            const auto &other_mover = fleet.movers[id];
            const auto &route = other_mover.route.route();
            around.neighbor_goals.push_back(!other_mover.moving() || other_mover.operator_held
                                                ? snapshot[id].position
                                            : route.empty() ? other_mover.destination
                                                            : route.front());
            if (motion.settings.profile == SteeringProfile::reciprocal) {
                // Movers stopped by traffic do not cooperate: the others avoid them alone.
                const auto &other = snapshot[id];
                around.agents.push_back({id, other.position, other.velocity, bounding_radius(other),
                                         other.motion != Motion::fixed &&
                                             !fleet.movers[id].coordination.junction_waiting &&
                                             !fleet.movers[id].coordination.corridor_waiting,
                                         other.half_extents});
            }
        }
    // A border within `limit` of the mover has its bounding box within `limit` too, so the
    // index skips only borders the distance test would reject, and returns the others in
    // ascending order, as the loop over every border did.
    const float limit =
        length(m.body.half_extents) + motion.speed * motion.horizon + motion.scaled(border_search_margin_mm);
    around.border_limit = limit;
    const auto borders = goals.floor.borders();
    if (borders_.size() <= i)
        borders_.resize(i + 1);
    borders_[i].query(goals.floor.border_index(),
                      {m.body.position - Vec2{limit, limit}, m.body.position + Vec2{limit, limit}},
                      motion.scaled(border_slack_mm), ids);
    for (auto id : ids) {
        const auto &edge = borders[id];
        if (distance_to_segment(m.body.position, edge.start, edge.end) <= limit) {
            around.edges.push_back(edge);
            around.border_ids.push_back(id);
        }
    }
    if (i < fleet.stops.size())
        around.edges.insert(around.edges.end(), fleet.stops[i].begin(), fleet.stops[i].end());
    step.around = &around;
}
} // namespace i4sim::detail
