#pragma once
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace i4sim::test {
inline MotionSettings chosen_under(MotionSettings motion, SteeringProfile profile, bool path_planning) {
    motion.profile = profile;
    motion.path_planning = path_planning;
    return motion;
}

inline std::array<MotionSettings, 3> where_reservations_rest(const MotionSettings &motion) {
    return {chosen_under(motion, SteeringProfile::original, true),
            chosen_under(motion, SteeringProfile::original, false),
            chosen_under(motion, SteeringProfile::reciprocal, false)};
}

inline MotionSettings without_what_rests(MotionSettings motion) {
    motion.planning.reservations = false;
    if (motion.profile == SteeringProfile::original) {
        motion.numerics.route_ties_by_travel = false;
        motion.geometry.guaranteed_avoidance = false;
        motion.planning.wait_for_graph = motion.planning.detour_clearance = motion.planning.demand_parking =
            false;
    }
    return motion;
}

class RunAndItsNamedTwin {
  public:
    RunAndItsNamedTwin(Simulation run, const MotionSettings &chosen) : run_(std::move(run)), named_(run_) {
        set(chosen);
    }
    void set(const MotionSettings &chosen) {
        run_.configure_motion(chosen);
        named_.configure_motion(without_what_rests(chosen));
        require_equal();
    }
    void change(const Blueprint &floor) {
        run_ = changed_floor(run_, floor);
        named_ = changed_floor(named_, floor);
        require_equal();
    }
    void tick(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            run_.tick();
            named_.tick();
            require_equal();
        }
    }
    const Simulation &run() const { return run_; }
    const Simulation &named() const { return named_; }

  private:
    void require_equal() const {
        REQUIRE(run_.fingerprint() == named_.fingerprint());
        for (std::size_t i = 0; i < run_.fleet().movers.size(); ++i) {
            CAPTURE(i);
            const auto &mover = run_.fleet().movers[i], &twin = named_.fleet().movers[i];
            REQUIRE(mover.parking == twin.parking);
            REQUIRE(run_.fleet().left_goal(i) == named_.fleet().left_goal(i));
            REQUIRE(run_.fleet().yields_to_cycle(i) == named_.fleet().yields_to_cycle(i));
            REQUIRE(std::ranges::equal(mover.route.route(), twin.route.route()));
        }
    }

    Simulation run_, named_;
};
}
