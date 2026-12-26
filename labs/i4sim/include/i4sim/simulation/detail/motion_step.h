#pragma once
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/detail/contact_resolver.h"
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/detail/mover_motion.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/neighbor_query.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/right_of_way_adapter.h"
#include "i4sim/simulation/detail/safety_stop.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/pipeline.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/view/debug_steer.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace i4sim::detail {
struct PrepareRoutes {
    void run(MotionTick &tick) const;
};

struct CoordinateTraffic {
    void run(MotionTick &tick) const;
};

using MoverPipeline = kinetra::Pipeline<MoverStep, NeighborQuery, ChooseTarget, MoverSteering, Accelerate,
                                        SafetyStop, Advance, TrackProgress, Arrive>;
namespace mover_step {
inline constexpr std::size_t neighbors = 0, steering = 2, safety_stop = 4, progress = 6;
}

class MoveMovers {
  public:
    void run(MotionTick &tick);

    MoverPipeline &steps() { return steps_; }
    const MoverPipeline &steps() const { return steps_; }
    void carry_over(const MoveMovers &before, const CarriedUnits &movers);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    MoverPipeline steps_;
    struct Moving {
        std::vector<MoverStep> steps;
        Moving() = default;
        Moving(const Moving &) {}
        Moving(Moving &&) noexcept = default;
        Moving &operator=(const Moving &) {
            steps.clear();
            return *this;
        }
        Moving &operator=(Moving &&) noexcept = default;
        ~Moving() = default;
    } moving_;
};

using MotionPipeline = kinetra::Pipeline<MotionTick, RightOfWayAdapter, PrepareRoutes, SnapshotBodies,
                                         CoordinateTraffic, MoveMovers, ContactResolver>;
namespace motion_system {
inline constexpr std::size_t right_of_way = 0, prepare_routes = 1, snapshot = 2, coordination = 3, movers = 4,
                             contacts = 5;
}

inline constexpr std::array<kinetra::SystemSwitch, MotionPipeline::size> motion_systems{{
    {"RIGHT OF WAY", motion_system::right_of_way, false},
    {"PREPARE ROUTES", motion_system::prepare_routes},
    {"SNAPSHOT BODIES", motion_system::snapshot, false},
    {"COORDINATE TRAFFIC", motion_system::coordination, false},
    {"MOVE MOVERS", motion_system::movers, false},
    {"RESOLVE CONTACTS", motion_system::contacts},
}};

class MotionStep {
  public:
    void run(Goals &goals, Production &production, const Planning *planning = nullptr) {
        MotionTick tick{goals, production, planning};
        pipeline_.run(tick);
    }

    std::uint64_t collisions() const { return contacts().collisions(); }
    std::uint64_t contact_ticks() const { return contacts().contact_ticks(); }
    double contact_seconds() const { return contacts().contact_seconds(); }
    std::uint64_t border_contact_ticks() const { return contacts().border_contact_ticks(); }
    std::size_t avoidance_limited() const { return steering().avoidance_limited(); }
    std::uint64_t infeasible_solves() const { return steering().infeasible_solves(); }
    std::uint64_t unguarded_solves() const { return steering().unguarded_solves(); }
    std::span<const kinetra::DirectedEdge> bound_by() const { return steering().bound_by(); }
    std::uint64_t safety_stops() const { return safety_stop().stops(); }
    std::uint64_t safety_stop_ticks() const { return safety_stop().stop_ticks(); }
    std::uint64_t safety_cuts() const { return safety_stop().cuts(); }
    std::uint64_t negligible_safety_cuts() const { return safety_stop().negligible_cuts(); }
    std::uint64_t border_safety_stop_ticks() const { return safety_stop().border_stop_ticks(); }
    std::uint64_t infeasible_safety_stop_ticks() const { return safety_stop().infeasible_stop_ticks(); }
    void diagnose_forces(bool enabled) { steering().diagnose_forces(enabled); }
    bool diagnosing_forces() const { return steering().diagnosing_forces(); }
    void record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected) {
        steering().record_aids(movers, selected);
    }
    const MoverAids *aids(std::size_t mover) const { return steering().aids(mover); }
    void keep_steering(bool keep) { steering().keep_inputs(keep); }
    void refill_steering(std::vector<Mover> &fleet) {
        SteeringReplay replay{steering(), fleet,
                              movers().steps().system<mover_step::neighbors>().surroundings()};
        refill_.run(replay);
    }
    bool system_on(std::size_t index) const { return pipeline_.enabled(index); }
    void switch_system(std::size_t index, bool on) {
        if (on)
            pipeline_.enable(index);
        else
            pipeline_.disable(index);
    }
    std::vector<std::string_view> systems_off() const {
        return kinetra::systems_off(pipeline_, motion_systems);
    }

    void carry_over(const MotionStep &before, const CarriedUnits &movers, NumberedBorders from,
                    NumberedBorders to);

    void end_right_of_way(Fleet &fleet, std::uint64_t tick, EventLog &log) {
        RightOfWayAdapter &right_of_way = pipeline_.system<motion_system::right_of_way>();
        right_of_way.end(fleet, tick, log);
    }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    const ContactResolver &contacts() const { return pipeline_.system<motion_system::contacts>(); }
    const MoveMovers &movers() const { return pipeline_.system<motion_system::movers>(); }
    MoveMovers &movers() { return pipeline_.system<motion_system::movers>(); }
    const MoverSteering &steering() const { return movers().steps().system<mover_step::steering>(); }
    MoverSteering &steering() { return movers().steps().system<mover_step::steering>(); }
    const SafetyStop &safety_stop() const { return movers().steps().system<mover_step::safety_stop>(); }

    MotionPipeline pipeline_;
    kinetra::RefillDiagnostics<ReplaySteering> refill_;
};
}
