#pragma once
#include "i4sim/simulation/detail/motion_tick.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace i4sim::detail {
struct ChooseTarget {
    void run(MoverStep &step) const;
};

struct ImprovedSteering {};
struct OriginalSteering {};
struct ExperimentalRvoSteering {};
struct ReciprocalSteering {};
kinetra::AvoidanceSettings reciprocal_avoidance(const PerTickSettings &motion);
std::optional<Vec2> resting_place(const FloorPlan &floor, const PerTickSettings &motion,
                                  const kinetra::Body &body, Vec2 target);
Vec2 trip_end(const FloorPlan &floor, const PerTickSettings &motion, const kinetra::Body &body,
              Vec2 destination);
bool cooperates(const Fleet &fleet, const kinetra::Body &body, std::size_t id);

using ProfileSteering =
    std::variant<ImprovedSteering, OriginalSteering, ExperimentalRvoSteering, ReciprocalSteering>;
ProfileSteering profile_steering(SteeringProfile profile);

class MoverSteering {
  public:
    using Record = kinetra::DiagnosticRecord<MoverAids, kinetra::NoForces, std::size_t>;

    void begin_tick(std::size_t movers, const PerTickSettings &motion);
    void run(MoverStep &step);
    void replay(std::vector<Mover> &movers, std::span<const Surroundings> around);

    std::size_t avoidance_limited() const { return avoidance_limited_; }
    std::uint64_t infeasible_solves() const { return infeasible_solves_; }
    std::uint64_t unguarded_solves() const { return unguarded_solves_; }
    std::span<const kinetra::DirectedEdge> bound_by() const { return bound_by_; }
    void carry_over(const MoverSteering &before);
    void keep_inputs(bool keep) { keep_inputs_ = keep; }
    bool keeps_inputs() const { return keep_inputs_; }
    void diagnose_forces(bool enabled) { record_.record_forces(enabled); }
    bool diagnosing_forces() const { return record_.records_forces(); }
    void record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected) {
        record_.record_aids(movers);
        record_.select(selected);
    }
    const MoverAids *aids(std::size_t mover) const { return record_.aids(mover); }
    Record &record() { return record_; }
    const Record &record() const { return record_; }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    struct Kept {
        bool steered{};
        kinetra::Body body, start;
        Vec2 target{};
        bool arrival{};
    };

    struct SteeringRead {
        const kinetra::Body &body, &start;
        Vec2 target;
        bool arrival;
        const Surroundings &around;
        const PerTickSettings &motion;
    };

    struct Steered {
        bool limited{}, infeasible{}, unguarded{};
        std::vector<std::uint64_t> bound_by{};
    };
    Steered steer(std::size_t index, Mover &m, const SteeringRead &read);
    struct Call;
    bool steer_as(const ImprovedSteering &, Call &call);
    bool steer_as(const OriginalSteering &, Call &call);
    bool steer_as(const ExperimentalRvoSteering &, Call &call);
    bool steer_as(const ReciprocalSteering &, Call &call);
    void collision_force(Call &call);
    void constrain(Call &call);

    std::size_t avoidance_limited_{};
    std::uint64_t infeasible_solves_{}, unguarded_solves_{};
    bool keep_inputs_{};
    Record record_;
    PerTickSettings motion_;
    std::vector<Kept> kept_;
    std::vector<kinetra::DirectedEdge> bound_by_;
    std::vector<kinetra::ValidBody> valid_agents_;
    std::vector<kinetra::Body> plain_neighbors_;
    const std::vector<kinetra::Body> &plain_neighbors(const Surroundings &around);
    std::vector<kinetra::AvoidanceAgent> guarded_agents_;
    std::span<const kinetra::AvoidanceAgent> guarded_agents(const Surroundings &around,
                                                            const PerTickSettings &motion);
};

struct SteeringReplay {
    MoverSteering &steering;
    std::vector<Mover> &movers;
    std::span<const Surroundings> around;
};

struct ReplaySteering {
    MoverSteering::Record &record(SteeringReplay &replay) const { return replay.steering.record(); }
    void run(SteeringReplay &replay) const { replay.steering.replay(replay.movers, replay.around); }
};
}
