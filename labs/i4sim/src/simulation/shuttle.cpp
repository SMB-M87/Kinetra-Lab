#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/simulation_constants.h"

#include <algorithm>

namespace i4sim::detail {
namespace {
bool same_stop(const Goals &goals, const Mover &m, Vec2 a, Vec2 b) {
    const auto stop = [&](Vec2 place) {
        return resting_place(goals.floor, goals.motion, m.body, place).value_or(place);
    };
    return kinetra::distance(stop(a), stop(b)) < goals.motion.scaled(same_point_mm);
}

bool waits(const Mover &m) {
    return m.lifecycle == MoverLifecycle::idle && m.goal_source == GoalKind::automatic && !m.operator_held;
}
}

void Shuttle::join(std::size_t mover, Vec2 from, Vec2 to) {
    leave(mover);
    members_.push_back({mover, {from, to}, 1});
    arrived_.reset();
}
void Shuttle::leave(std::size_t mover) {
    std::erase_if(members_, [&](const Member &member) { return member.mover == mover; });
}
bool Shuttle::contains(std::size_t mover) const {
    return std::any_of(members_.begin(), members_.end(),
                       [&](const Member &member) { return member.mover == mover; });
}
std::vector<ShuttleLeg> Shuttle::update(const Goals &goals, std::uint64_t pause_steps) {
    const auto &movers = goals.fleet.movers;
    std::erase_if(members_, [&](const Member &member) {
        const auto &m = movers.at(member.mover);
        const bool sent_to_park = m.goal_source == GoalKind::parking_staging ||
                                  (m.moving() && m.goal_source == GoalKind::automatic);
        return m.lifecycle == MoverLifecycle::unreachable || m.product ||
               (sent_to_park && !same_stop(goals, m, m.parking, member.ends[member.heading]));
    });
    std::vector<ShuttleLeg> legs;
    bool all_arrived = !members_.empty();
    for (const auto &member : members_) {
        const auto &m = movers[member.mover];
        const Vec2 end = member.ends[member.heading];
        const bool arrived = waits(m) && same_stop(goals, m, m.destination, end);
        if (waits(m) && !arrived)
            legs.push_back({member.mover, end});
        all_arrived = all_arrived && arrived;
    }
    if (!all_arrived) {
        arrived_.reset();
        return legs;
    }
    if (!arrived_)
        arrived_ = goals.tick;
    if (goals.tick - *arrived_ < pause_steps)
        return {};
    arrived_.reset();
    for (auto &member : members_) {
        member.heading = 1 - member.heading;
        legs.push_back({member.mover, member.ends[member.heading]});
    }
    return legs;
}
}
