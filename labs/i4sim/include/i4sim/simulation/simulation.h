#pragma once
// The headless i4sim factory simulation: movers carry products between producers on a
// grid factory floor, under one of four steering profiles and optional traffic policies.
// See docs/factory-simulation-architecture.md for the policies and labs/i4sim/README.md
// for the structure behind this facade.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/events.h"
#include "i4sim/simulation/motion_aids.h"
#include <cstdint>
#include <filesystem>
#include <kinetra/simulation/steering.h>
#include <kinetra/simulation/weighted_grid.h>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace i4sim {
namespace detail {
class SimulationCore;
}
/// How movers steer around each other and the walls.
enum class SteeringProfile {
    /// Priority steering followed by Kinetra's seek-and-avoid steering; the default.
    improved,
    /// Priority steering alone, as in the original factory.
    original,
    /// Tangent steering around predicted conflicts; experimental.
    experimental_rvo,
    /// Kinetra's reciprocal avoidance with rectangular envelopes.
    reciprocal,
};
/// The profile label shared by the debug menu and inspector.
const char *profile_name(SteeringProfile profile);
/// Whether `profile` can run predictive passing. The other profiles ignore
/// `MotionSettings::predictive_passing`.
constexpr bool supports_predictive_passing(SteeringProfile profile) {
    return profile == SteeringProfile::improved || profile == SteeringProfile::reciprocal;
}
/// Whether `profile` can run RIGHT OF WAY. Only Improved's steering and Reciprocal's avoidance
/// read the fixed body a right of way marks, so the other profiles ignore
/// `MotionSettings::right_of_way`.
constexpr bool supports_right_of_way(SteeringProfile profile) {
    return profile == SteeringProfile::improved || profile == SteeringProfile::reciprocal;
}
/// Most ticks per second Simulation::updates_per_second accepts.
inline constexpr unsigned most_updates_per_second = 1000000;
/// Most ticks one Simulation::advance runs unless it is given another limit: the backlog cap
/// of i4sim's clock before its rate could exceed 10,000.
inline constexpr std::uint64_t default_tick_limit = 256;
/// Longest prediction horizon `Simulation::configure_motion` accepts, in steps: the limit of
/// Kinetra's priority and tangent steering, 1024. In seconds it is this divided by
/// `MotionSettings::steps_per_second`: 5.12 s at the default 200, and the default 0.16 s
/// horizon runs at up to 6,400 steps per second.
inline constexpr int longest_horizon_steps = kinetra::longest_prediction_steps;
/// Fewest and most steps per simulated second `Simulation::configure_motion` accepts.
inline constexpr unsigned fewest_steps_per_second = 1, most_steps_per_second = 100000;
/// Motion and traffic settings of a simulation; see `Simulation::configure_motion`.
struct MotionSettings {
    /// How movers steer; Improved by default.
    SteeringProfile profile{SteeringProfile::improved};
    /// Movers follow an A* route over the grid cells. Off, each mover steers straight at
    /// its goal and only local steering and the borders keep it on the floor; a goal still
    /// needs a grid route to be accepted. Suits open floors: steering alone cannot leave a
    /// concave pocket.
    bool path_planning{true};
    /// Route costs grow where movers stand, so A* routes around crowds.
    bool heatmap{true};
    /// Movers that make no progress get a Navigation route around blocked cells and movers.
    bool recovery{};
    /// Movers returning to park wait at a staging place while their parking place lies on
    /// another mover's route.
    bool parking_traffic{};
    /// Junctions admit one mover at a time.
    bool junction_traffic{};
    /// Single-cell corridors admit one direction at a time and recover head-on standstills.
    bool corridor_traffic{};
    /// Oncoming movers on the open floor agree on side lanes (Improved and Reciprocal only).
    bool predictive_passing{};
    /// Maximum speed in millimeters per second, maximum acceleration in millimeters per
    /// second squared, and prediction horizon in seconds: 2 mm, 0.6 mm and 32 steps at the
    /// default step. In `double`, so that the default step converts them exactly.
    double speed{400}, force{24000}, horizon{0.16};
    /// Steps per simulated second: one step lasts `1 / steps_per_second` seconds. Every
    /// duration of the simulation (stalls, waits, retries, processing) is in seconds and
    /// counts `round(seconds * steps_per_second)` steps, at least one. In
    /// `fewest_steps_per_second..most_steps_per_second`, with the horizon at most
    /// `longest_horizon_steps` steps.
    unsigned steps_per_second{200};
    /// Gives a parked blocker a temporary refuge if that opens a checked route.
    bool make_way{};
    /// A mover that already carries a product, stands at its holding place, and whose product
    /// heads its producer queue, leaves only along a route checked against stationary movers,
    /// as a newly allocated mover does. This holds for a queued product and for one
    /// rescheduled away from a processing place. Without such a route it stays and tries
    /// again every step, for at most 6 seconds; then it departs as without the
    /// check. Without the check, such a mover also takes a checked route when there is one,
    /// and the plain route at once when there is none. A mover still driving to its holding
    /// place, or leaving a processing place, takes the plain route.
    bool departure_check{};
    /// A mover that stalls because a neighbor drives it back from its goal, or one of two that
    /// stall head-on, gets the right of way for 2.4 seconds: it keeps steering at its goal and
    /// the others no longer count on it to make room; a head-on neighbor steps aside and back
    /// off its leg. See `Coordination::right_of_way`. Only under the profiles of
    /// `supports_right_of_way`.
    bool right_of_way{};
    /// SAFETY STOP: just before a mover moves, its move is cut short where it would come
    /// within 0.05 mm of another mover, where that one stands now, or of a border, whatever
    /// steering chose; the mover brakes at once. Movers then never touch, under every
    /// profile, unless they start touching. On by default; `Simulation::safety_stops()`
    /// counts how often steering needed it.
    bool safety_stop{true};
};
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
/// Top speed of `settings` in millimeters per step, the unit of a mover's `body.velocity`.
float speed_per_step(const MotionSettings &settings);
/// Acceleration limit of `settings` in millimeters per step squared, the unit of a mover's
/// `body.acceleration`.
float force_per_step(const MotionSettings &settings);
/// Prediction horizon of `settings` in steps.
float horizon_steps(const MotionSettings &settings);
/// Steps that `seconds` last at the step of `settings`: `round(seconds * steps_per_second)`,
/// at least one, and the largest count for a duration too long to count (or not a number).
std::uint64_t steps_in(double seconds, const MotionSettings &settings);
/// The two products of the original factory.
enum class ProductKind { trimmer, personalized };
/// Where a product is in its recipe.
enum class ProductState {
    /// Needs a producer for its next step, or a mover.
    waiting,
    /// On its mover, on the way to the producer.
    transporting,
    /// At the producer, waiting to become the head of its queue.
    queued,
    /// Being processed.
    processing,
    /// Recipe done; the product leaves the open products at the end of the tick.
    completed,
};
/// The interactions that make a product of `kind`, in order. The span views static storage,
/// so asking for a recipe every tick allocates nothing.
std::span<const Interaction> recipe(ProductKind kind);
/// Where a mover is in reaching its goal.
enum class MoverLifecycle {
    /// No active goal: the mover arrived, or never had a goal.
    idle,
    /// The mover follows a route to `Mover::destination`.
    moving,
    /// The last goal had no route; the mover stays until it gets a new goal.
    unreachable,
};
/// Who chose a mover's current goal.
enum class GoalKind {
    /// The factory: production, parking, or none yet.
    automatic,
    /// An operator command (`Simulation::move_to`). The factory does not allocate the mover
    /// until it arrives; a new goal on the way keeps it manual.
    manual,
    /// Parking traffic: the mover waits at a staging place because its own parking place
    /// lies on another mover's route. Survives arrival; any new goal replaces it.
    parking_staging,
    /// Temporary trip to a refuge or back to reserved parking.
    making_way,
};
/// What traffic coordination decided for a mover in the last tick. Several fields can be
/// true at once; all are false again at the start of the next coordination.
struct Coordination {
    /// Stopped before a junction that admitted another mover.
    bool junction_waiting{};
    /// Waiting, before a junction or corridor, because its exit space is not free.
    bool exit_waiting{};
    /// Stopped before a corridor, or held by corridor recovery.
    bool corridor_waiting{};
    /// Backing out of a corridor to a refuge during corridor recovery.
    bool corridor_retreating{};
    /// Following the temporary targets of a predictive passing plan.
    bool passing{};
    /// Holding the right of way after a neighbor pushed it back from its goal, or stood
    /// head-on with it (RIGHT OF WAY).
    bool right_of_way{};
};
/// One transport mover: its definition, physical state, goal and statistics. Positions are
/// in millimeters, velocities in millimeters per step and accelerations in millimeters per
/// step squared (`speed_per_step`); the tick counts are counts of steps. Only Simulation
/// changes a mover.
struct Mover {
    /// The blueprint entry: id, model and start corner.
    MoverDefinition definition;
    /// The physical box: center, half extents, velocity and acceleration.
    kinetra::Body body;
    /// Center at the start of the last tick, in millimeters; drawing blends it with
    /// `body.position` by Simulation::interpolation(). Never read by the simulation.
    Vec2 previous_position;
    /// Center of the mover's own parking place, from the blueprint, and of its current goal.
    Vec2 parking, destination;
    /// Where the mover is in reaching `destination`.
    MoverLifecycle lifecycle{MoverLifecycle::idle};
    /// Who chose `destination`.
    GoalKind goal{GoalKind::automatic};
    /// Held by the operator (`Simulation::toggle_mover`): the mover stands still and keeps
    /// its goal and product.
    bool held{};
    /// Product the mover carries, by id.
    std::optional<std::uint64_t> product;
    /// Remaining waypoints to `destination`; the last one is the destination.
    std::vector<Vec2> route;
    /// Steering components of the last tick, for debug drawing and the inspector. While
    /// Simulation::diagnose_forces() is off, only the parts that move the mover are filled:
    /// all of them under Original; `collision`, `border` and `acceleration` under the other
    /// profiles, and `seek` and `predictive` too under Reciprocal; the rest are zero.
    kinetra::SteeringForces forces;
    /// Ticks without a product, ticks with one, producer interactions served, and ticks
    /// spent touching another mover or a border.
    std::uint64_t idle_ticks{}, transport_ticks{}, interactions{}, collision_ticks{};
    /// Consecutive waiting ticks at the last observation and total waiting ticks this run.
    std::uint64_t current_wait_ticks{}, total_wait_ticks{};
    /// Distance travelled, in millimeters.
    double distance{};
    /// The route came from route recovery (Navigation around blocked cells and movers).
    bool detour{};
    Coordination coordination;
    /// Touched another mover or a border in the last tick.
    bool contacting{};
    /// True while the mover follows a route.
    bool moving() const { return lifecycle == MoverLifecycle::moving; }
};
/// Summary of a mover's state for the HUD, in the order Simulation reports it.
enum class MoverStatus { held, corridor_retreat, passing_detour, unreachable, allocated, available };
/// The first status that applies to `mover`: held, then corridor retreat, passing detour,
/// unreachable, allocated to a product, and otherwise available for a manual goal.
MoverStatus mover_status(const Mover &mover);
/// Why Simulation::move_to or shuttle refused a manual goal, in the order they are checked.
enum class GoalRejection {
    /// The operator holds the mover.
    held,
    /// The mover carries a product.
    carrying,
    /// The destination lies in a blocked cell or off the floor.
    blocked,
    /// The mover's footprint fits nowhere in the destination's cell.
    no_room,
    /// No route for the mover's footprint leads from where it stands to the destination.
    unreachable,
};
/// Outcome of a manual goal: accepted, or the reason it was refused. True when accepted.
struct GoalResult {
    /// Empty when the goal was accepted.
    std::optional<GoalRejection> rejection;
    explicit operator bool() const { return !rejection; }
};
/// One producer (robot or manual station) and its queue.
struct Producer {
    /// The blueprint entry: id, model, position and processing corner.
    ProducerDefinition definition;
    /// Blocked by the operator (`Simulation::toggle_producer`): it accepts no product and
    /// pauses its processing.
    bool blocked{};
    /// Products assigned to this producer, by id; the head is processed next. A vector, not
    /// a deque: production reads the size of every supporting producer's queue when it looks
    /// for a waiting product's producer, which a deque computes from its blocks, and a queue
    /// holds no more than the open products, which `Simulation::add_product` keeps to the
    /// number of movers.
    std::vector<std::uint64_t> queue;
    /// Product being processed, by id.
    std::optional<std::uint64_t> product;
    /// Ticks left of the current interaction.
    unsigned remaining{};
    /// Interactions done, ticks spent processing, and ticks with an empty queue.
    std::uint64_t interactions{}, processing_ticks{}, idle_ticks{};
};
/// One product and its progress through its recipe.
struct Product {
    /// Unique per simulation, from 1.
    std::uint64_t id{};
    ProductKind kind{};
    ProductState state{ProductState::waiting};
    /// Index of the next recipe interaction.
    std::size_t step{};
    /// Indices of the mover carrying it and of its current producer.
    std::optional<std::size_t> mover, producer;
    /// Tick it was opened and tick it completed, and ticks spent in transport and processing.
    std::uint64_t created{}, finished{}, transport_ticks{}, processing_ticks{};
    /// Distance its mover travelled while carrying it, in millimeters.
    double distance{};
};
/// Deterministic local replacement for the original actor/message orchestration.
/// One tick runs one step of `MotionSettings::steps_per_second`; the motion settings and
/// every rule are in millimeters and seconds, so a shorter step simulates the same factory
/// more finely. Elapsed wall-clock seconds select how many ticks run.
///
/// A facade: every call forwards to a private implementation that composes the floor plan,
/// traffic, predictive passing, production and motion components. With the same blueprint,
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
    struct PassingDetails {
        /// Plan ID and index of the other participant in movers().
        std::uint64_t id;
        std::size_t partner;
        /// Whether the movers have reached their lane entries, and whether this mover is yielding.
        bool crossing, waiting;
        /// This mover's current target in millimeters.
        Vec2 target;
    };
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
    // Copies are deep: tests copy a running simulation to branch off a replay.
    std::unique_ptr<detail::SimulationCore> core_;
};
} // namespace i4sim
