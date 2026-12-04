#pragma once
// The i4sim data model: the motion settings and the movers, producers and products that
// `Simulation` and its components hold, and the outcomes of its commands. Plain data and the
// free functions over it; the components include this header, and callers reach the data
// through `Simulation` and its views.
#include "i4sim/blueprint/blueprint.h"

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/steering.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace i4sim {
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
/// Longest prediction horizon `Simulation::configure_motion` accepts, in steps: the limit of
/// Kinetra's priority and tangent steering, 1024. In seconds it is this divided by
/// `MotionSettings::steps_per_second`: 5.12 s at the default 200, and the default 0.16 s
/// horizon runs at up to 6,400 steps per second.
inline constexpr int longest_horizon_steps = kinetra::longest_prediction_steps;
/// Fewest and most steps per simulated second `Simulation::configure_motion` accepts.
inline constexpr unsigned fewest_steps_per_second = 1, most_steps_per_second = 100000;
/// The switches of the numerical foundation (#244): one flag per behavior change of its plan,
/// each off by default so that a run keeps today's results, until the plan's last step turns
/// every one on, removes it and records once (D10). Set only by a bench variant's `numerics`
/// object, never by a blueprint or scenario.
struct NumericsSettings {
    /// Step 4 (D7): every rounding guard sized relative to the magnitudes it compares. Kinetra's
    /// settings get `kinetra::ToleranceMode::relative`, SAFETY STOP's flush is derived by
    /// `kinetra::clear_box_move`, and the distance within which two places are the same is a
    /// `kinetra::rounding_guard` of their coordinates; none of them is scaled by the blueprint's
    /// `length_scale` any more. Model thresholds keep their millimeters, SAFETY STOP's border
    /// gap among them, which acts as one (safety_stop.cpp). Off: every guard absolute, as before.
    bool relative_guards{};
    /// Step 7 (D4): the time constants of Improved's and Reciprocal's steering, Improved's seek
    /// (`response_seconds`) and Reciprocal's overlap escape (`reaction_seconds`), relax
    /// exactly over one step (`kinetra::Relaxation::exact`): the gap closes by
    /// `1 - e^(-step / time constant)` in a step, as the continuous model does at every step,
    /// where the linear relaxation closes it all at the default step, whose length both time
    /// constants have. Reciprocal's seek stays linear: it only sets the preferred velocity, which
    /// the avoidance replaces every step, and relaxed exactly it pulled that velocity back more
    /// weakly at the default step, which widened the passing distance by up to 6 mm there.
    /// Original and Experimental RVO keep theirs. Off: linear, as before.
    bool exact_relaxation{};
    /// Step 8 (D6): SAFETY STOP cuts every pair of movers at the time of impact of its relative
    /// move (`kinetra::box_pair_time_of_impact`), both movers, from where they stood at the start
    /// of the tick, in rounds that each read the last round's moves until no move changes; then
    /// every mover moves. The result depends on no mover order, and a pair stops at the safety
    /// gap at every step. Borders stay fixed boxes. Off: each mover in fleet order is cut against
    /// its neighbors where they stand when its turn comes, those earlier in the fleet already
    /// moved, as before.
    bool pair_time_of_impact{};
    /// With `pair_time_of_impact`: a mover that moves away from its partner on the axis of impact
    /// keeps its move, and the partner closing in on it is cut against where it ends the step,
    /// instead of both being cut to their shared time of impact (D6). A leader no longer brakes
    /// for a faster follower; every pair is still checked as a whole before anyone moves. Off:
    /// both are cut, as D6 settled.
    bool receding_keeps_move{};
    /// SAFETY STOP, sequential and at the pair time of impact: a mover that rounding put a hair
    /// inside a neighbor or border on one axis, within the flush, counts as leaving it on that axis
    /// only once it is out to touching (`kinetra::FlushExit::at_touch`). Until then its move on
    /// the other axis is cut, so it cannot end overlapping on both. Off: it counts as leaving as
    /// soon as it moves away by however little (`kinetra::FlushExit::moving_away`), and could slide
    /// into the obstacle on the other axis, as before.
    bool flush_exit_at_touch{};
    /// A mover that waits for a producer at a holding place instead of its enclosed parking place
    /// does not wait in a passage one cell wide (`detail::FloorPlan::passage_cell`), as between two
    /// producers, where it closes the way through for every other mover (#244). Off: the nearest
    /// free cell, as before.
    bool holding_avoids_passages{};
    /// Improved's steering avoids with Kinetra's bounded escape (`kinetra::SteerAvoidance::
    /// bounded_escape`): no step's velocity change carries the velocity across the edge of a
    /// look ahead; inside a neighbor's clearance the mover slides out; against a moving neighbor
    /// each takes half of a correction; a neighbor in front of the goal is passed at top speed;
    /// the floor's borders are its walls, so it takes no side one of them closes, and where
    /// every side is closed it backs away. The plain escape switched on and off at the edge of
    /// its look ahead and, at the default step, chattered there in place: a velocity change of
    /// 120 mm/s a step against an approach of 30 to 60 mm/s (#244). Reciprocal's seek has no
    /// obstacles and is not affected. Off: the plain escape, as before.
    bool bounded_escape{};
    /// #363: an arrival ends the trip's count of steps without progress
    /// (`RouteProgress::no_progress`), as a new goal does. Off: an arriving mover keeps the
    /// count it had, until its next goal resets it, so the plan toward that goal and
    /// `Simulation::stalled()` can read the last trip's stall.
    bool arrival_resets_progress{};
};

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
    /// Route recovery: movers that make no progress get a Navigation route around blocked
    /// cells and movers. The scenario and sweep field `recovery` and the RECOVERY row.
    bool route_recovery{};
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
    /// default step. In `double`, so that the default step converts them exactly. The acceleration
    /// limit is `force` in a scenario or sweep file and the FORCE row of the debug menu.
    double speed{400}, acceleration_limit{24000}, horizon{0.16};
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
    /// profile, unless they start touching. On by default; `Simulation::motion().safety_stops()`
    /// counts how often steering needed it.
    bool safety_stop{true};
    /// The numerical foundation's switches, every one off by default.
    NumericsSettings numerics;
};
/// Top speed of `settings` in millimeters per step, the unit of a mover's `body.velocity`.
float speed_per_step(const MotionSettings &settings);
/// Acceleration limit of `settings` in millimeters per step squared, the unit of a mover's
/// `body.acceleration`.
float acceleration_limit_per_step(const MotionSettings &settings);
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
/// The settings of every mover's kinetra::RouteFollower (`Mover::route`). The simulation
/// decides when a mover plans and when it arrives: it plans after sustained lack of progress,
/// by its own counters, and starts a trip with `follow(route)` only for a route it found, so
/// a failed plan keeps the route; it ends the trip itself when the mover arrives. So the
/// follower never plans (an infinite replan interval) and never ends a trip (an arrival
/// distance of zero), and the replan policies only say what the simulation does.
inline constexpr kinetra::RouteFollowerSettings route_settings{
    .replan_interval = std::numeric_limits<float>::infinity(),
    .arrival_distance = 0,
    .replan_goal = kinetra::ReplanGoal::kept,
    .failed_replan = kinetra::FailedReplan::keeps_route,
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
    GoalKind goal_source{GoalKind::automatic};
    /// Held by the operator (`Simulation::toggle_mover`): the mover stands still and keeps
    /// its goal and product.
    bool operator_held{};
    /// Product the mover carries, by id.
    std::optional<std::uint64_t> product;
    /// The trip along the route to `destination`: `route.route()` holds the waypoints still
    /// ahead, the next one first, and the last one is the destination, or within
    /// `same_point_mm` of it after a recovery detour. It follows a trip exactly while the
    /// mover is `moving()`, and passes waypoints by i4sim's rule (`PassWithinReach`) once a
    /// tick, before the mover steers.
    kinetra::RouteFollower route{route_settings};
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
/// A mover's active predictive passing plan.
struct PassingDetails {
    /// Plan ID and index of the other participant in the fleet.
    std::uint64_t id;
    std::size_t partner;
    /// Whether the movers have reached their lane entries, and whether this mover is yielding.
    bool crossing, waiting;
    /// This mover's current target in millimeters.
    Vec2 target;
};
} // namespace i4sim
