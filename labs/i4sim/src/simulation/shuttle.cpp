#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/mover_steering.h"

#include <algorithm>

namespace i4sim::detail {
namespace {
bool parks_at(const Goals &goals, const Mover &m, Vec2 end) {
    const Vec2 parked = trip_end(goals.floor, goals.motion, m.body, m.parking);
    const Vec2 stop = trip_end(goals.floor, goals.motion, m.body, end);
    return kinetra::distance(parked, stop) <= goals.motion.same_point(parked, stop);
}

bool has_arrived(const Mover &m) {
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
               (sent_to_park && !parks_at(goals, m, member.ends[member.heading]));
    });
    const bool all_arrived =
        !members_.empty() && std::all_of(members_.begin(), members_.end(), [&](const Member &member) {
            return has_arrived(movers[member.mover]);
        });
    if (!all_arrived) {
        arrived_.reset();
        return {};
    }
    if (!arrived_)
        arrived_ = goals.tick;
    if (goals.tick - *arrived_ < pause_steps)
        return {};
    arrived_.reset();
    std::vector<ShuttleLeg> legs;
    for (auto &member : members_) {
        member.heading = 1 - member.heading;
        legs.push_back({member.mover, member.ends[member.heading]});
    }
    return legs;
}
}
