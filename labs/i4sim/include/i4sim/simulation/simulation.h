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
#include "i4sim/simulation/detail/per_tick_settings.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/model.h"
#include "i4sim/simulation/motion_aids.h"
#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/progress_windows.h>
#include <kinetra/simulation/steering.h>
#include <kinetra/simulation/weighted_grid.h>

#include <cstdint>
#include <filesystem>
#include <istream>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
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

    // The simulation's own state.

    /// The blueprint the simulation was built from.
    const Blueprint &blueprint() const;
    /// Ticks run so far.
    std::uint64_t ticks() const;
    /// Simulated seconds run so far: each tick adds the length of its step.
    double time() const;
    /// True when the route progress counter has reached 0.6 seconds without corridor
    /// waiting, corridor retreat or predictive passing. Throws std::out_of_range for
    /// an unknown mover. The inspector uses `stalls().details()` for diagnosed episodes.
    bool stalled(std::size_t mover) const;
    /// The motion settings in use.
    const MotionSettings &motion_settings() const;
    /// Seed of the workload generator. With the blueprint, the motion settings and the
    /// commands given, it reproduces a run tick for tick.
    std::uint32_t seed() const;
    /// Fraction of the next tick that advance() has accumulated, in [0, 1): how far drawing
    /// should blend from each mover's `previous_position` to its `body.position`. One unless
    /// `running`, so a paused, finished or single-stepped scene shows its exact state.
    double interpolation() const;
    /// The current run state.
    RunState state() const;
    /// True in `RunState::running`.
    bool running() const;
    /// Whether `tick` adds a random product while fewer products than movers are open.
    bool workload() const;
    /// Ticks per wall-clock second.
    unsigned updates_per_second() const;
    /// Writes `summary.json` with run totals and per-mover, per-producer and per-product
    /// statistics into `directory`, creating it. Throws std::runtime_error when the file
    /// cannot be written.
    void dump(const std::filesystem::path &directory) const;

    // Views: each component, read-only, with its own queries; their contracts, an unknown
    // index included, are in the component's header. Indices of movers, producers, junctions
    // and corridors are positions in the respective lists. A view is valid as long as the
    // simulation.

    /// The movers, in blueprint order, and what traffic coordination decided for them.
    const detail::Fleet &fleet() const { return fleet_; }
    /// The route grid with its blocked cells and current heatmap weights, the borders, and
    /// the junctions and corridors.
    const detail::FloorPlan &floor_plan() const { return floor_; }
    /// The producers, open and completed products, and the count of completed products.
    const detail::Production &production() const { return production_; }
    /// Junction and corridor traffic: exit reservations and corridor recoveries.
    const detail::Traffic &traffic() const { return traffic_; }
    /// Predictive passing: the active plans and each participant's target.
    const detail::PredictivePassing &passing() const { return passing_; }
    /// The motion of the last tick: contacts, SAFETY STOP, limited avoidance, steering
    /// diagnostics and motion aids.
    const detail::MotionStep &motion() const { return motion_step_; }
    /// Stall episodes and their diagnosis at onset.
    const detail::StallDetector &stalls() const { return stalls_; }
    /// How long a mover has waited, as the experiments' objective counts waiting: by
    /// displacement in windows of a tenth of a second (`FlowMetrics::waiting_by_displacement()`,
    /// with the default `FlowLimits`), not by one step's speed, so the same at every step.
    struct MoverWait {
        /// Seconds of the consecutive windows that counted as waiting, up to the last that
        /// closed; zero when that one did not count.
        double current{};
        /// Seconds of every window that counted as waiting in this run.
        double total{};
    };
    /// Mover `index`'s wait; zero for an index without a mover.
    MoverWait waiting(std::size_t index) const;
    /// The recorded events (`record_events`).
    const detail::EventLog &event_log() const { return log_; }
    /// The movers that shuttle (`shuttle`).
    const detail::Shuttle &shuttle() const { return shuttle_; }

    // Commands: every change of the simulation goes through these.

    /// Replaces the motion settings, in any run state; bodies do not move. Clears the
    /// coordination state of the features it turns off: junction and corridor state, and
    /// passing plans, which end as `PassingEnd::disabled`. Only a change of `path_planning`
    /// or `heatmap` plans every moving mover's route again, which also ends its passing
    /// plan and corridor recovery; turning `route_recovery` off does so for movers on a recovery
    /// detour. Every other change keeps routes, plans and progress, so
    /// setting the same settings again changes nothing. A change of `steps_per_second`
    /// converts each mover's velocity and acceleration to the new step, so it keeps its
    /// speed in millimeters per second; every count of steps that runs across it (progress,
    /// a stall, a wait, a retry, an interaction, a right of way) counts its earlier steps at
    /// the new length. Throws std::invalid_argument for an unknown profile, a speed, acceleration
    /// limit or horizon that is not finite and positive, a step outside
    /// `fewest_steps_per_second..most_steps_per_second`, or a horizon of more than
    /// `longest_horizon_steps` steps; the settings are then unchanged.
    void configure_motion(MotionSettings settings);
    /// Whether the system at `index` of the motion tick's pipeline (`detail::motion_systems`)
    /// runs in each tick; every one does in a new simulation. Throws std::out_of_range when
    /// `index >= detail::MotionPipeline::size`.
    bool system_on(std::size_t index) const;
    /// Switches the system at `index` of the motion tick's pipeline on or off, in any run
    /// state, from the next tick on. A debug function (kinetra::Pipeline): only the debug
    /// menu's SYSTEMS rows switch a system, those with a row in `detail::motion_systems`, and a
    /// restart carries their switches over; a result with a system off is not a result of
    /// i4sim. Switching RIGHT OF WAY off ends
    /// every right of way at once, with an event per holder, as turning its setting off does;
    /// switching RESOLVE CONTACTS off clears every mover's `contacting`, which nothing updates
    /// while it is off. Copying the simulation copies the switches. Throws std::out_of_range
    /// when `index >= detail::MotionPipeline::size`.
    void switch_system(std::size_t index, bool on);
    /// The labels of the motion systems that are off (`detail::motion_systems`), in tick
    /// order; empty while every one runs.
    std::vector<std::string_view> systems_off() const;
    /// Turns the event log on or off; it is off for a new simulation. Recording only
    /// observes: it never changes a decision. Turning it off keeps the events so far,
    /// and copying the simulation copies its log.
    void record_events(bool enabled);
    /// Drops the events recorded so far, recording or not: for a long run that writes them
    /// elsewhere as they come, such as the window's run log (kinetra::EventLog::clear()).
    void clear_events() { log_.clear(); }
    /// Keeps, from the next tick on, what each mover's steering read in the last tick, so that
    /// advance() can show a later choice of diagnose_forces() or record_aids() at once, also
    /// while paused. Off for a new simulation, so that a headless run copies nothing; an
    /// interactive view turns it on. Like recording, it only observes.
    void keep_steering(bool keep);
    /// Turns the steering diagnostics on or off: the parts of each mover's `forces` that only
    /// a view shows, which priority steering computes besides the collision force. They are
    /// off for a new simulation and fill from the next tick once turned on, or under
    /// keep_steering() at the next advance(), from the last tick's steering. Like recording,
    /// they only observe: a run is the same tick for tick either way.
    void diagnose_forces(bool enabled);
    /// Records the motion aids of `movers` from the next tick on, for a view that draws them:
    /// the mover `selected`, or every mover, or none, which computes none and is what a new
    /// simulation starts with. Under keep_steering() the next advance() fills them at once
    /// from the last tick's steering, so a paused simulation shows the choice too. Like
    /// recording, they only observe: a run is the same tick for tick either way. A `selected`
    /// outside the fleet aids no mover.
    void record_aids(kinetra::AidedBodies movers, std::optional<std::size_t> selected = std::nullopt);
    /// Runs one tick when `paused` and stays `paused`, or ends `finished` at the time cap.
    /// Does nothing in any other state.
    void single_step();
    /// Moves a `paused` simulation to `running`; a `finished` one stays finished.
    void run();
    /// Moves a `running` simulation to `paused`; a `finished` one stays finished.
    void pause();
    /// Turns the random workload on or off; open products stay.
    void set_workload(bool enabled);
    /// Runs as many ticks as `elapsed` seconds hold at the current update rate, at most
    /// `tick_limit`, while `running`. A longer backlog is dropped, so a rate the processor
    /// cannot reach slows the simulation down; the fraction of the next tick carries over.
    /// Then it runs the refill step (kinetra::RefillDiagnostics): under keep_steering(), when
    /// diagnose_forces() or record_aids() chose otherwise since the last tick, it fills the
    /// forces and aids again from that tick's steering, bit for bit what it would have
    /// recorded under the choice, and moves nothing.
    /// Throws std::invalid_argument for a negative or non-finite `elapsed`.
    void advance(double elapsed, std::uint64_t tick_limit = default_tick_limit);
    /// advance() as a kinetra::TimeControl holds the run: `mode` running runs the ticks due at
    /// the update rate times `speed` while `running`; `paused` runs none; `single_tick` runs
    /// exactly one while `paused`, as single_step() does, whatever `elapsed` and `tick_limit`
    /// are. A mode the run state does not allow (running while paused, a single tick while
    /// running, anything once finished) runs no tick. The speed slows the rate and keeps each
    /// tick's length, so a run at ¼ reaches in four times the time exactly the ticks of a run
    /// at 1; a new speed starts blending from the current positions. Throws
    /// std::invalid_argument, before anything changes, for a negative or non-finite `elapsed`
    /// or a `speed` outside (0, 1].
    void advance(double elapsed, kinetra::RunMode mode, double speed,
                 std::uint64_t tick_limit = default_tick_limit);
    /// Runs one tick while `running`, and does nothing otherwise. The tick whose step reaches
    /// the blueprint's time cap moves the simulation to `finished`.
    void tick();
    /// Sets how many ticks one wall-clock second holds, in 1..most_updates_per_second
    /// (default 200), and drops the time accumulated so far. It plays the factory in real
    /// time when it equals `MotionSettings::steps_per_second`. Throws std::invalid_argument
    /// outside that range.
    void updates_per_second(unsigned rate);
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

    // The snapshot (SMB-M87/Kinetra#426, i4sim/simulation/snapshot.h).

    /// A hash of what decides how the simulation goes on: the run state, the ticks, the
    /// workload, the seed, every mover's place, motion, goal, product and hold, and every
    /// product's state and step (kinetra::Fingerprint). Equal for two simulations that ran
    /// alike, and for one and the simulation restored() makes of what it store()d.
    std::uint64_t fingerprint() const;
    /// Writes the simulation as its recipe and its journal: the blueprint, the seed, and every
    /// command that changed it since it was built, in order, with the ticks run between them
    /// (configure_motion, switch_system, run, pause, single_step, set_workload,
    /// updates_per_second, add_product, toggle_mover, toggle_producer, move_to, shuttle and the
    /// ticks of tick() and advance()). What only records or shows (record_events,
    /// keep_steering, diagnose_forces, record_aids) and the debug switches of the mover steps
    /// (`motion().steps()`) are not journaled. Text, every number exact; begins with the line
    /// `i4sim-journal 1`.
    void store(std::ostream &out) const;
    /// The simulation store() wrote, built from its blueprint and seed and given its journal
    /// again, so it stands where the stored one stood. Costs as much as the stored run did.
    /// Throws std::runtime_error that says what is wrong for anything that is not such a
    /// journal, and what the simulation's commands throw for one that does not fit its blueprint.
    static Simulation restored(std::istream &in);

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
    /// The tick itself, which tick() and single_step() journal each in their own way.
    void step_tick();
    /// Adds `line` to the journal, after the ticks run since its last line.
    void journal(std::string line);

    RunState state_{RunState::paused};
    bool workload_{true};
    MotionSettings motion_;
    /// `motion_` at its step.
    detail::PerTickSettings step_{detail::per_tick_settings(motion_)};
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
    /// The movers' waiting by displacement (waiting()), observed after every tick, and what it
    /// observes of each mover, refilled every tick.
    kinetra::ProgressWindows waiting_;
    std::vector<kinetra::ProgressSample> waiting_samples_;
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
    /// The journal of store(): its lines, and the ticks of tick() since its last line.
    std::vector<std::string> journal_;
    std::uint64_t journal_ticks_{};
};
} // namespace i4sim
