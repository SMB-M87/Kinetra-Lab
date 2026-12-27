#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/disruption.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/model.h"
#include "i4sim/simulation/motion_aids.h"
#include <istream>
#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/progress_windows.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/steering.h>
#include <kinetra/simulation/weighted_grid.h>
#include <ostream>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
inline constexpr unsigned most_updates_per_second = 1000000;
inline constexpr std::uint64_t default_tick_limit = 256;
enum class RunState {
    paused,
    running,
    finished,
};
inline constexpr double shuttle_pause_seconds = 2;
class Simulation {
  public:
    explicit Simulation(Blueprint blueprint, std::uint32_t seed = 42);

    const Blueprint &blueprint() const;
    std::uint64_t ticks() const;
    double time() const;
    double time_at(std::uint64_t tick) const;
    double shown_time() const;
    bool stalled(std::size_t mover) const;
    const MotionSettings &motion_settings() const;
    std::uint32_t seed() const;
    double interpolation() const;
    RunState state() const;
    bool running() const;
    bool workload() const;
    unsigned updates_per_second() const;
    [[nodiscard]] std::string summary() const;

    const detail::Fleet &fleet() const { return fleet_; }
    const detail::FloorPlan &floor_plan() const { return floor_; }
    const detail::Production &production() const { return production_; }
    bool has_room(std::size_t mover, std::size_t station) {
        return production_.has_room(fleet_.movers[mover], station, goals());
    }
    const detail::Traffic &traffic() const { return traffic_; }
    const detail::PredictivePassing &passing() const { return passing_; }
    const detail::Planning &planning() const { return planning_; }
    const detail::MotionStep &motion() const { return motion_step_; }
    const detail::StallDetector &stalls() const { return stalls_; }
    struct MoverWait {
        double current{};
        double total{};
    };
    MoverWait waiting(std::size_t index) const;
    kinetra::WaitForGraph wait_graph() const;
    struct FleetTotals {
        double distance{}, waiting{}, seconds{};
    };
    FleetTotals fleet_totals() const;
    const detail::EventLog &event_log() const { return log_; }
    const detail::Shuttle &shuttle() const { return shuttle_; }

    void configure_motion(MotionSettings settings);
    bool system_on(std::size_t index) const;
    void switch_system(std::size_t index, bool on);
    std::vector<std::string_view> systems_off() const;
    void record_events(bool enabled);
    void clear_events() { log_.clear(); }
    void keep_steering(bool keep);
    void diagnose_forces(bool enabled);
    void record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected = std::nullopt);
    void single_step();
    void run();
    void pause();
    void set_workload(bool enabled);
    void advance(double elapsed, std::uint64_t tick_limit = default_tick_limit);
    void advance(double elapsed, kinetra::RunMode mode, double speed,
                 std::uint64_t tick_limit = default_tick_limit);
    void tick();
    void updates_per_second(unsigned rate);
    std::uint64_t add_product(ProductKind kind);
    void toggle_mover(std::size_t index);
    void toggle_producer(std::size_t index);
    bool disrupt(Disruption disruption);
    void schedule(std::vector<ScheduledDisruption> schedule);
    bool has_target(const Disruption &disruption) const;
    bool disrupted(DisruptionKind kind, std::size_t target) const;
    const std::vector<AppliedDisruption> &disruptions() const { return disruptions_; }
    const std::vector<ScheduledDisruption> &scheduled() const { return scheduled_; }
    std::span<const ScheduledDisruption> still_scheduled() const {
        return std::span(scheduled_).subspan(next_scheduled_);
    }
    const std::vector<FloorChange> &floor_changes() const { return floor_changes_; }
    friend Simulation changed_floor(const Simulation &simulation, Blueprint floor);
    friend Simulation trial_of_change(const Simulation &simulation, Blueprint floor);
    GoalResult move_to(std::size_t index, Vec2 destination);
    GoalResult shuttle(std::size_t index, Vec2 destination);

    Simulation(const Simulation &other);
    Simulation &operator=(const Simulation &other);
    Simulation(Simulation &&other) noexcept;
    Simulation &operator=(Simulation &&other) noexcept;
    ~Simulation();

    std::uint64_t fingerprint() const;
    void store(std::ostream &out) const;
    static Simulation restored(std::istream &in);

  private:
    enum class Purpose { run, trial };
    Simulation(Blueprint blueprint, std::uint32_t seed, Purpose purpose);
    static Simulation changed(const Simulation &before, Blueprint floor, Purpose purpose);
    detail::Goals goals() { return {floor_, fleet_, traffic_, passing_, log_, step_, ticks_}; }
    std::uint64_t finishing_tick() const;
    void settle_previous_positions();
    GoalResult send_manual(std::size_t index, Vec2 target);
    void turn_shuttle();
    void apply_scheduled();
    std::size_t reroute_for_aisles(bool opened);
    detail::EventLog log_with_ends() const;
    void carry_disruptions(const Simulation &before, const detail::CarriedPieces &pieces);
    void carry_waiting(const Simulation &before, const detail::CarriedPieces &pieces);
    void store_floor_changes(kinetra::StateWriter &state) const;
    void restore_floor_changes(kinetra::StateReader &state);
    void restore_disruptions(kinetra::StateReader &state);

    RunState state_{RunState::paused};
    bool workload_{true};
    MotionSettings motion_;
    detail::PerTickSettings step_{detail::per_tick_settings(motion_)};
    Blueprint blueprint_;
    detail::FloorPlan floor_;
    detail::Traffic traffic_;
    detail::PredictivePassing passing_;
    detail::EventLog log_;
    detail::Fleet fleet_;
    detail::Production production_;
    detail::Planning planning_;
    detail::MotionStep motion_step_;
    detail::Shuttle shuttle_;
    detail::StallDetector stalls_;
    kinetra::ProgressWindows waiting_;
    std::vector<kinetra::ProgressSample> waiting_samples_;
    std::vector<std::size_t> waiting_tracks_;
    std::size_t waiting_track_count_{};
    double departed_distance_{}, fleet_seconds_offset_{};
    detail::MakeWay make_way_;
    std::uint32_t seed_;
    kinetra::RunClock run_{200};
    unsigned ups_{200};
    std::uint64_t ticks_{};
    struct StepChange {
        std::uint64_t ticks{};
        double time{};
        unsigned steps_before{};
    };
    std::vector<StepChange> step_changes_;
    std::vector<AppliedDisruption> disruptions_;
    std::vector<ScheduledDisruption> scheduled_;
    std::size_t next_scheduled_{};
    std::vector<FloorChange> floor_changes_;
};
}
