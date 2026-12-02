#pragma once
// The headless i4sim factory simulation: movers carry products between producers on a
// grid factory floor, under one of four steering profiles and optional traffic policies.
// See docs/factory-simulation-architecture.md for the policies and labs/i4sim/README.md
// for the structure behind this facade.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/event_log.h"
#include "i4sim/simulation/detail/fleet.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/step_motion.h"
#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/model.h"
#include "i4sim/simulation/motion_aids.h"
#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/steering.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace i4sim {
/// Most ticks per second Simulation::updates_per_second accepts.
inline constexpr unsigned most_updates_per_second = 1000000;
/// Most ticks one Simulation::advance runs unless it is given another limit: the backlog cap
/// of i4sim's clock before its rate could exceed 10,000.
inline constexpr std::uint64_t default_tick_limit = 256;
/// Whether a simulation advances. Every simulation starts `paused`.
enum class RunState {
    /// Stopped by the operator; `Simulation::run` resumes it.
    paused,
    /// `tick` and `advance` move the simulation forward.
    running,
    /// The blueprint's time cap was reached; no further tick runs.
    finished,
};
/// Seconds shuttling movers stand at their ends before they turn together. See
/// `Simulation::shuttle`.
inline constexpr double shuttle_pause_seconds = 2;
/// Deterministic local replacement for the original actor/message orchestration.
/// One tick runs one step of `MotionSettings::steps_per_second`; the motion settings and
/// every rule are in millimeters and seconds, so a shorter step simulates the same factory
/// more finely. Elapsed wall-clock seconds select how many ticks run.
///
/// Holds the floor plan, traffic, predictive passing, production and motion components as
/// values and runs the tick over them; a copy is deep. With the same blueprint,
/// seed, settings and commands, two simulations run identically, tick for tick. Indices
/// of movers, producers, junctions and corridors are positions in the respective lists.
/// Not thread-safe.
class Simulation {
  public:
    /// Builds the floor, movers and producers of `blueprint`; `seed` seeds the workload.
    /// Starts `paused` with default motion settings and the workload on. Throws
    /// std::runtime_error when a mover starts in a forbidden cell.
    explicit Simulation(Blueprint blueprint, std::uint32_t seed = 42);
    /// The blueprint the simulation was built from.
    const Blueprint &blueprint() const;
    /// All movers, in blueprint order.
    const std::vector<Mover> &movers() const;
    /// All producers, in blueprint order.
    const std::vector<Producer> &producers() const;
    /// Open products; completed ones leave this list.
    const std::vector<Product> &products() const;
    /// The route grid with its blocked cells and current heatmap weights.
    const kinetra::WeightedGrid &grid() const;
    /// Segments between free and blocked space, including the outer edge.
    std::span<const kinetra::Segment> borders() const;
    /// Ticks run so far.
    std::uint64_t ticks() const;
    /// Simulated seconds run so far: each tick adds the length of its step.
    double time() const;
    /// Products whose recipe completed.
    std::uint64_t completed() const;
    /// Contacts that started: a mover pair or mover-border pair that keeps touching counts once.
    std::uint64_t collisions() const;
    /// Movers with infeasible reciprocal constraints or overridden avoidance in the last movement tick.
    std::size_t avoidance_limited() const;
    /// SAFETY STOP: stops that started, over the whole run; a mover stopped in consecutive
    /// ticks counts once. Each one is a tick in which steering would have let it touch.
    std::uint64_t safety_stops() const;
    /// Ticks summed over every mover that SAFETY STOP stopped.
    std::uint64_t safety_stop_ticks() const;
    /// Automatic parking returns temporarily staged outside active departure routes.
    std::size_t parking_waiting() const;
    /// Number of isolated single-cell junctions the floor has.
    std::size_t junction_count() const;
    /// Center of junction `index`. Throws std::out_of_range for an unknown junction.
    Vec2 junction_center(std::size_t index) const;
    /// Movers stopped before a junction in the last tick.
    std::size_t junction_waiting() const;
    /// Movers stopped in the last tick because the exit space behind a junction or
    /// corridor was not free.
    std::size_t junction_exit_waiting() const;
    /// Exit space reserved behind the mover admitted to junction `index`, if any. Throws
    /// std::out_of_range for an unknown junction.
    std::optional<kinetra::Aabb> junction_exit_reservation(std::size_t index) const;
    /// Number of straight single-cell corridors between rooms that the floor has.
    std::size_t corridor_count() const;
    /// Movers stopped before or held in a corridor in the last tick.
    std::size_t corridor_waiting() const;
    /// Corridors with an active recovery.
    std::size_t corridor_recovering() const;
    /// Where `mover` retreats in a corridor recovery, if it yields in one. Throws
    /// std::out_of_range for an unknown mover.
    std::optional<Vec2> corridor_retreat_target(std::size_t mover) const;
    /// Bounds of corridor `index`. Throws std::out_of_range for an unknown corridor.
    kinetra::Aabb corridor_bounds(std::size_t index) const;
    /// Exit space reserved behind the mover admitted to corridor `index`, if any. Throws
    /// std::out_of_range for an unknown corridor.
    std::optional<kinetra::Aabb> corridor_exit_reservation(std::size_t index) const;
    /// Active predictive passing plans.
    std::size_t predictive_pairs() const;
    /// The temporary target `mover` follows in a passing plan, if it is in one: its braking
    /// point while it waits for a mover in its lane, otherwise its entry or exit target. Throws
    /// std::out_of_range for an unknown mover.
    std::optional<Vec2> passing_target(std::size_t mover) const;
    /// The mover's active passing plan, if any. Throws std::out_of_range for an unknown mover.
    std::optional<PassingDetails> passing_details(std::size_t mover) const;
    /// True when the route progress counter has reached 0.6 seconds without corridor
    /// waiting, corridor retreat or predictive passing. Throws std::out_of_range for
    /// an unknown mover. The inspector uses stall_details() for diagnosed episodes.
    bool stalled(std::size_t mover) const;
    /// Diagnosis of the active stall episode at the last completed tick, if any.
    /// Throws std::out_of_range for an unknown mover.
    std::optional<StallDetails> stall_details(std::size_t mover) const;
    /// The motion settings in use.
    const MotionSettings &motion_settings() const;
    /// Replaces the motion settings, in any run state; bodies do not move. Clears the
    /// coordination state of the features it turns off: junction and corridor state, and
    /// passing plans, which end as `PassingEnd::disabled`. Only a change of `path_planning`
    /// or `heatmap` plans every moving mover's route again, which also ends its passing
    /// plan and corridor recovery; turning `recovery` off does so for movers on a recovery
    /// detour. Every other change keeps routes, plans and progress, so
    /// setting the same settings again changes nothing. A change of `steps_per_second`
    /// converts each mover's velocity and acceleration to the new step, so it keeps its
    /// speed in millimeters per second; every count of steps that runs across it (progress,
    /// a stall, a wait, a retry, an interaction, a right of way) counts its earlier steps at
    /// the new length. Throws std::invalid_argument for an unknown profile, a speed, force
    /// or horizon that is not finite and positive, a step outside
    /// `fewest_steps_per_second..most_steps_per_second`, or a horizon of more than
    /// `longest_horizon_steps` steps; the settings are then unchanged.
    void configure_motion(MotionSettings settings);
    /// Ticks summed over all touching mover and mover-border pairs.
    std::uint64_t contact_ticks() const;
    /// Seed of the workload generator. With the blueprint, the motion settings and the
    /// commands given, it reproduces a run tick for tick.
    std::uint32_t seed() const;
    /// Turns the event log on or off; it is off for a new simulation. Recording only
    /// observes: it never changes a decision. Turning it off keeps the events so far,
    /// and copying the simulation copies its log.
    void record_events(bool enabled);
    /// Whether events are being recorded.
    bool recording_events() const;
    /// Turns the steering diagnostics on or off: the parts of each mover's `forces` that only
    /// a view shows, which priority steering computes besides the collision force. They are
    /// off for a new simulation and fill from the next tick once turned on. Like recording,
    /// they only observe: a run is the same tick for tick either way.
    void diagnose_forces(bool enabled);
    /// Whether the steering diagnostics are on.
    bool diagnosing_forces() const;
    /// Records the motion aids of `movers` from the next tick on, for a view that draws them:
    /// the mover `selected`, or every mover, or none, which computes none and is what a new
    /// simulation starts with. Like recording, they only observe: a run is the same tick for
    /// tick either way. A `selected` outside the fleet aids no mover.
    void record_aids(AidedMovers movers, std::optional<std::size_t> selected = std::nullopt);
    /// What mover `index`'s steering took into account in the last tick, while it is aided.
    /// Null for a mover that did not steer in that tick (held, standing, a manual target it
    /// reached) or is not aided, and while nothing is recorded. Valid until the next tick.
    const MoverAids *aids(std::size_t index) const;
    /// Passing, contact, stall and make-way events recorded while recording was on, oldest first. The
    /// log grows without bound while recording is on. The span is valid until the next
    /// call that can record (a tick, a goal, a motion change); copy what must outlive it.
    std::span<const SimulationEvent> events() const;
    /// Runs one tick when `paused` and stays `paused`, or ends `finished` at the time cap.
    /// Does nothing in any other state.
    void single_step();
    /// Fraction of the next tick that advance() has accumulated, in [0, 1): how far drawing
    /// should blend from each mover's `previous_position` to its `body.position`. One unless
    /// `running`, so a paused, finished or single-stepped scene shows its exact state.
    double interpolation() const;
    /// The current run state.
    RunState state() const;
    /// True in `RunState::running`.
    bool running() const;
    /// Moves a `paused` simulation to `running`; a `finished` one stays finished.
    void run();
    /// Moves a `running` simulation to `paused`; a `finished` one stays finished.
    void pause();
    /// Whether `tick` adds a random product while fewer products than movers are open.
    bool workload() const;
    /// Turns the random workload on or off; open products stay.
    void set_workload(bool enabled);
    /// Runs as many ticks as `elapsed` seconds hold at the current update rate, at most
    /// `tick_limit`, while `running`. A longer backlog is dropped, so a rate the processor
    /// cannot reach slows the simulation down; the fraction of the next tick carries over.
    /// Throws std::invalid_argument for a negative or non-finite `elapsed`.
    void advance(double elapsed, std::uint64_t tick_limit = default_tick_limit);
    /// Runs one tick while `running`, and does nothing otherwise. The tick whose step reaches
    /// the blueprint's time cap moves the simulation to `finished`.
    void tick();
    /// Sets how many ticks one wall-clock second holds, in 1..most_updates_per_second
    /// (default 200), and drops the time accumulated so far. It plays the factory in real
    /// time when it equals `MotionSettings::steps_per_second`. Throws std::invalid_argument
    /// outside that range.
    void updates_per_second(unsigned rate);
    /// Ticks per wall-clock second.
    unsigned updates_per_second() const;
    /// Opens a product of `kind` and returns its id. Throws std::runtime_error when as
    /// many products are open as there are movers.
    std::uint64_t add_product(ProductKind kind);
    /// Holds or releases mover `index`; holding stops it at once. Throws std::out_of_range
    /// for an unknown mover.
    void toggle_mover(std::size_t index);
    /// Blocks or unblocks producer `index`. Throws std::out_of_range for an unknown producer.
    void toggle_producer(std::size_t index);
    /// Sends mover `index` to `destination` (a mover center, in millimeters) as a manual
    /// goal. Where the mover's footprint does not fit around `destination`, as within half
    /// a mover of a wall or a blocked cell, the goal becomes the nearest point of the same
    /// cell where it fits, so a click on free floor is not refused. Returns the reason, and
    /// changes nothing, when the mover is held or carries a product, the destination cell is
    /// blocked or off the floor, the footprint fits nowhere in that cell, or no route
    /// exists. A mover that shuttles stops shuttling when the goal is accepted. Throws
    /// std::out_of_range for an unknown mover.
    GoalResult move_to(std::size_t index, Vec2 destination);
    /// Sends mover `index` to `destination` like `move_to`, and then back and forth between
    /// its current position and `destination`. All shuttling movers turn together: once
    /// every one of them has arrived and none is held, they stand `shuttle_pause_seconds`
    /// and then each heads for its other end. A mover stops shuttling when it gets a
    /// manual goal, a product or a factory goal, or when a leg has no route; the others
    /// carry on. Calling it again for a shuttling mover replaces both ends, and `destination`
    /// moves to where the footprint fits as in `move_to`. Returns the reason, and changes
    /// nothing, when `move_to` would refuse. Throws std::out_of_range for an unknown mover.
    GoalResult shuttle(std::size_t index, Vec2 destination);
    /// True while mover `index` shuttles. Throws std::out_of_range for an unknown mover.
    bool shuttling(std::size_t index) const;
    /// Writes `summary.json` with run totals and per-mover, per-producer and per-product
    /// statistics into `directory`, creating it. Throws std::runtime_error when the file
    /// cannot be written.
    void dump(const std::filesystem::path &directory) const;

    /// Copies the whole simulation state, including the event log; the copy runs on
    /// independently. A moved-from simulation may only be assigned to or destroyed.
    Simulation(const Simulation &other);
    /// Replaces this simulation with a deep copy of `other`.
    Simulation &operator=(const Simulation &other);
    /// Takes over `other`'s state; `other` is left moved-from.
    Simulation(Simulation &&other) noexcept;
    /// Takes over `other`'s state; `other` is left moved-from.
    Simulation &operator=(Simulation &&other) noexcept;
    ~Simulation();

  private:
    /// The goal view over this simulation's components at the current tick.
    detail::Goals goals() { return {floor_, fleet_, traffic_, passing_, log_, step_, ticks_}; }
    /// The tick at which the blueprint's time cap ends the run at the current step.
    std::uint64_t finishing_tick() const;
    /// Aligns every mover's previous position with its current one.
    void settle_previous_positions();
    /// Gives mover `index` the manual goal `target`, moved to where its footprint fits, when
    /// move_to's conditions allow it; leaves shuttle membership alone. Returns the reason,
    /// changing nothing, otherwise.
    GoalResult send_manual(std::size_t index, Vec2 target);
    /// Sends the legs the shuttle asks for after this tick; a mover whose leg is
    /// rejected leaves the shuttle.
    void turn_shuttle();

    RunState state_{RunState::paused};
    bool workload_{true};
    MotionSettings motion_;
    /// `motion_` at its step.
    detail::StepMotion step_{detail::step_motion(motion_)};
    // Declared before the components that are built from it.
    Blueprint blueprint_;
    detail::FloorPlan floor_;
    detail::Traffic traffic_;
    detail::PredictivePassing passing_;
    detail::EventLog log_;
    detail::Fleet fleet_;
    detail::Production production_;
    detail::MotionStep motion_step_;
    detail::Shuttle shuttle_;
    detail::StallDetector stalls_;
    detail::MakeWay make_way_;
    std::uint32_t seed_;
    /// The ticks of each advance() at the update rate; no time passes while not running.
    kinetra::RunClock run_{200};
    unsigned ups_{200};
    std::uint64_t ticks_{};
    /// Simulated seconds and ticks at the last change of the step: `time()` adds the ticks
    /// since at the current step.
    double time_at_step_change_{};
    std::uint64_t ticks_at_step_change_{};
};
} // namespace i4sim
