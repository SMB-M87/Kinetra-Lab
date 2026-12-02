#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/simulation.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace i4sim {
using namespace kinetra;
using namespace detail;
namespace {
/// The point of `target`'s cell nearest to `target` where a footprint of `half` fits, or
/// nothing when it fits nowhere there. Each axis keeps the target's coordinate or moves it
/// to the cell's inner box, half a footprint from the cell's sides, so a footprint that is
/// in the way only of a wall or a blocked neighbor on one side moves along one axis.
std::optional<Vec2> fitting_goal(const WeightedGrid &grid, Vec2 cell_size, int cell, Vec2 target, Vec2 half) {
    const auto center = grid.center(cell);
    const auto inner = [](float value, float middle, float side, float half_side) {
        // A footprint wider than the cell only fits where the neighbors leave room, and then
        // best centered in it.
        if (2 * half_side > side)
            return middle;
        return std::clamp(value, middle - side / 2 + half_side, middle + side / 2 - half_side);
    };
    const float xs[]{target.x, inner(target.x, center.x, cell_size.x, half.x)};
    const float ys[]{target.y, inner(target.y, center.y, cell_size.y, half.y)};
    std::optional<Vec2> best;
    for (const float x : xs)
        for (const float y : ys) {
            const Vec2 candidate{x, y};
            if (grid.cell(candidate) == cell && grid.clear(candidate, candidate, half) &&
                (!best || distance(candidate, target) < distance(*best, target)))
                best = candidate;
        }
    return best;
}
} // namespace
bool Simulation::stalled(std::size_t index) const {
    const auto &m = fleet_.movers.at(index);
    return fleet_.progress[index].no_progress >= step_.stall && !m.coordination.corridor_retreating &&
           !m.coordination.corridor_waiting && !m.coordination.passing;
}
Simulation::Simulation(Blueprint b, std::uint32_t seed)
    : blueprint_(std::move(b)), floor_(blueprint_), traffic_(floor_), production_(blueprint_, seed),
      stalls_(blueprint_.movers.size()), seed_(seed) {
    for (const auto &definition : blueprint_.movers) {
        Mover m;
        m.definition = definition;
        m.body.shape = Shape::box;
        m.body.motion = Motion::controlled;
        m.body.half_extents = mover_spec(definition.model).dimension / 2;
        fleet_.max_half.x = std::max(fleet_.max_half.x, m.body.half_extents.x);
        fleet_.max_half.y = std::max(fleet_.max_half.y, m.body.half_extents.y);
        m.body.position = definition.position + m.body.half_extents;
        m.parking = m.destination = m.previous_position = m.body.position;
        if (floor_.grid().blocked(floor_.grid().cell(m.parking)))
            throw std::runtime_error("Mover starts in a forbidden cell: " + definition.id);
        fleet_.movers.push_back(m);
    }
    fleet_.progress.resize(fleet_.movers.size());
    traffic_.configure(floor_, step_);
    // Every mover stands at its parking place now: one that can reach no processing goal
    // past the others has an enclosed parking place.
    std::vector<Vec2> goals;
    for (const auto &p : blueprint_.producers)
        goals.push_back(floor_.processing_goal(p.processing_position));
    for (std::size_t i = 0; i < fleet_.movers.size(); ++i)
        fleet_.enclosed.push_back(enclosed(floor_, fleet_, i, goals));
    floor_.update_heatmap(fleet_.movers, motion_.heatmap);
}
double Simulation::time() const {
    return time_at_step_change_ + double(ticks_ - ticks_at_step_change_) / motion_.steps_per_second;
}
std::uint64_t Simulation::finishing_tick() const {
    if (!std::isfinite(blueprint_.time_cap))
        return std::numeric_limits<std::uint64_t>::max();
    // The first tick whose end reaches the cap. Without a change of step the product is exact
    // for the bundled caps (50 s * 200 = 10,000); the tolerance keeps a cap that a change of
    // step left a rounding error short of a whole step from costing one more tick.
    const double remaining = (blueprint_.time_cap - time_at_step_change_) * motion_.steps_per_second;
    if (remaining <= 0)
        return ticks_at_step_change_;
    const double steps = std::ceil(remaining - 1e-9 * std::max(1.0, remaining));
    if (steps >= double(std::numeric_limits<std::uint64_t>::max() - ticks_at_step_change_))
        return std::numeric_limits<std::uint64_t>::max();
    return ticks_at_step_change_ + std::uint64_t(steps);
}
void Simulation::configure_motion(MotionSettings settings) {
    if (int(settings.profile) < int(SteeringProfile::improved) ||
        int(settings.profile) > int(SteeringProfile::reciprocal) || !std::isfinite(settings.speed) ||
        settings.speed <= 0 || !std::isfinite(settings.force) || settings.force <= 0 ||
        !std::isfinite(settings.horizon) || settings.horizon <= 0 ||
        settings.steps_per_second < fewest_steps_per_second ||
        settings.steps_per_second > most_steps_per_second ||
        horizon_steps(settings) > float(longest_horizon_steps))
        throw std::invalid_argument("Invalid motion settings");
    const auto step = step_motion(settings);
    // A speed per step this small or large is no factory; it also keeps the conversions finite.
    if (!(step.speed > 0) || !(step.force > 0) || !std::isfinite(step.speed) || !std::isfinite(step.force))
        throw std::invalid_argument("Invalid motion settings");
    // Only these two settings change what a route is. Replanning for any other change sent
    // movers onto routes planned from mid-aisle with the heatmap of that moment, sometimes
    // head-on into others, and reset the progress that lets a stuck mover replan.
    const bool heatmap_changes = settings.heatmap != motion_.heatmap;
    const bool routes_change = heatmap_changes || settings.path_planning != motion_.path_planning;
    const bool passing_ends = PredictivePassing::enabled(motion_) && !PredictivePassing::enabled(settings);
    const auto right_of_way_runs = [](const MotionSettings &motion) {
        return motion.right_of_way && supports_right_of_way(motion.profile);
    };
    const bool right_of_way_ends = right_of_way_runs(motion_) && !right_of_way_runs(settings);
    traffic_.configure(floor_, step);
    for (auto &m : fleet_.movers) {
        auto &coordination = m.coordination;
        if (!settings.junction_traffic)
            coordination.junction_waiting = false;
        if (!settings.corridor_traffic)
            coordination.corridor_waiting = coordination.corridor_retreating = false;
        if (!coordination.junction_waiting && !coordination.corridor_waiting)
            coordination.exit_waiting = false;
    }
    fleet_.stops.clear();
    if (settings.steps_per_second != motion_.steps_per_second) {
        // Each mover keeps its velocity in millimeters per second: per step it scales with the
        // step's length, its acceleration with the square. The time run so far stays, and
        // counts of steps go on counting (see Simulation::configure_motion).
        time_at_step_change_ = time();
        ticks_at_step_change_ = ticks_;
        const float ratio = float(double(motion_.steps_per_second) / settings.steps_per_second);
        for (auto &m : fleet_.movers) {
            m.body.velocity = m.body.velocity * ratio;
            m.body.acceleration = m.body.acceleration * (ratio * ratio);
        }
        // Drawing blends from the start of the last tick, which the change does not move.
        settle_previous_positions();
    }
    motion_ = settings;
    step_ = step;
    // The tick refreshes the heatmap every `heatmap_period_seconds`; only switching it on or off
    // needs the new weights now.
    if (heatmap_changes)
        floor_.update_heatmap(fleet_.movers, motion_.heatmap);
    if (passing_ends)
        passing_.disable(floor_, fleet_, step_, ticks_, log_);
    if (right_of_way_ends)
        motion_step_.end_right_of_way(fleet_, ticks_, log_);
    for (auto &m : fleet_.movers) {
        m.body.velocity = limited(m.body.velocity, step_.speed);
        if (!settings.parking_traffic && m.goal == GoalKind::parking_staging)
            goals().set(m, m.parking);
        else if (m.moving() && m.goal != GoalKind::making_way &&
                 (routes_change || (m.detour && !settings.recovery))) {
            // Setting the same goal again replans the route but keeps its origin. A recovery
            // detour ends with recovery: a mover keeping one would skip its own obstruction
            // replanning, and nothing else would free it.
            const auto goal = m.goal;
            goals().set(m, m.destination);
            m.goal = goal;
        }
    }
}
void Simulation::single_step() {
    if (state_ != RunState::paused)
        return;
    state_ = RunState::running;
    tick();
    if (state_ == RunState::running)
        state_ = RunState::paused;
}
void Simulation::run() {
    if (state_ == RunState::paused)
        state_ = RunState::running;
}
void Simulation::pause() {
    if (state_ == RunState::running)
        state_ = RunState::paused;
}
void Simulation::updates_per_second(unsigned rate) {
    if (rate < 1 || rate > most_updates_per_second)
        throw std::invalid_argument("UPS must be in 1.." + std::to_string(most_updates_per_second));
    ups_ = rate;
    run_.rate(rate);
    // The new clock starts with no accumulated time; blending from the last tick's start
    // would draw the movers a tick back.
    settle_previous_positions();
}
void Simulation::settle_previous_positions() {
    for (auto &m : fleet_.movers)
        m.previous_position = m.body.position;
}
void Simulation::advance(double elapsed, std::uint64_t tick_limit) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Invalid elapsed time");
    const auto count =
        run_.advance(elapsed, tick_limit, running() ? kinetra::RunMode::running : kinetra::RunMode::paused);
    // The first running frame after a pause aligns previous positions with the current ones,
    // so drawing does not step back behind the state shown.
    if (run_.resumed())
        settle_previous_positions();
    for (std::uint64_t i = 0; i < count && running(); ++i)
        tick();
}
std::uint64_t Simulation::add_product(ProductKind kind) {
    return production_.add_product(kind, fleet_.movers.size(), ticks_);
}
void Simulation::toggle_mover(std::size_t index) {
    auto &m = fleet_.movers.at(index);
    m.held = !m.held;
    if (m.held)
        m.body.velocity = {};
}
void Simulation::toggle_producer(std::size_t index) {
    production_.toggle_producer(index);
}
GoalResult Simulation::move_to(std::size_t index, Vec2 target) {
    const auto result = send_manual(index, target);
    if (result)
        shuttle_.leave(index);
    return result;
}
GoalResult Simulation::shuttle(std::size_t index, Vec2 target) {
    const auto start = fleet_.movers.at(index).body.position;
    const auto result = send_manual(index, target);
    if (result)
        shuttle_.join(index, start, fleet_.movers[index].destination);
    return result;
}
bool Simulation::shuttling(std::size_t index) const {
    if (index >= fleet_.movers.size())
        throw std::out_of_range("Mover index");
    return shuttle_.contains(index);
}
void Simulation::turn_shuttle() {
    for (const auto &leg : shuttle_.update(fleet_.movers, ticks_, steps_in(shuttle_pause_seconds, motion_)))
        if (!send_manual(leg.mover, leg.destination))
            shuttle_.leave(leg.mover);
}
GoalResult Simulation::send_manual(std::size_t index, Vec2 target) {
    auto &m = fleet_.movers.at(index);
    const auto &grid = floor_.grid();
    if (m.held)
        return {GoalRejection::held};
    if (m.product)
        return {GoalRejection::carrying};
    const int cell = grid.cell(target);
    if (grid.blocked(cell))
        return {GoalRejection::blocked};
    const auto goal = fitting_goal(grid, blueprint_.cell_size, cell, target, m.body.half_extents);
    if (!goal)
        return {GoalRejection::no_room};
    if (grid.path(m.body.position, *goal, m.body.half_extents).empty())
        return {GoalRejection::unreachable};
    goals().set(m, *goal);
    m.goal = GoalKind::manual;
    return {};
}
std::size_t Simulation::parking_waiting() const {
    return static_cast<std::size_t>(
        std::count_if(fleet_.movers.begin(), fleet_.movers.end(),
                      [](const Mover &m) { return m.goal == GoalKind::parking_staging; }));
}
Vec2 Simulation::junction_center(std::size_t index) const {
    if (index >= floor_.junction_count())
        throw std::out_of_range("Junction index");
    return floor_.zones()[index].center;
}
std::size_t Simulation::corridor_waiting() const {
    return static_cast<std::size_t>(
        std::count_if(fleet_.movers.begin(), fleet_.movers.end(),
                      [](const Mover &m) { return m.coordination.corridor_waiting; }));
}
Aabb Simulation::corridor_bounds(std::size_t index) const {
    if (index >= corridor_count())
        throw std::out_of_range("Corridor index");
    const auto &zone = floor_.zones()[floor_.junction_count() + index];
    return {zone.center - zone.half_extents, zone.center + zone.half_extents};
}
std::optional<Aabb> Simulation::corridor_exit_reservation(std::size_t index) const {
    if (index >= corridor_count())
        throw std::out_of_range("Corridor index");
    return traffic_.exit_reservation(floor_.junction_count() + index);
}
std::size_t Simulation::junction_waiting() const {
    return static_cast<std::size_t>(
        std::count_if(fleet_.movers.begin(), fleet_.movers.end(),
                      [](const Mover &m) { return m.coordination.junction_waiting; }));
}
std::size_t Simulation::junction_exit_waiting() const {
    return static_cast<std::size_t>(
        std::count_if(fleet_.movers.begin(), fleet_.movers.end(),
                      [](const Mover &m) { return m.coordination.exit_waiting; }));
}
std::optional<Aabb> Simulation::junction_exit_reservation(std::size_t index) const {
    if (index >= floor_.junction_count())
        throw std::out_of_range("Junction index");
    return traffic_.exit_reservation(index);
}
std::optional<Vec2> Simulation::passing_target(std::size_t mover) const {
    if (mover >= fleet_.movers.size())
        throw std::out_of_range("Mover index");
    return passing_.target(mover);
}
std::optional<PassingDetails> Simulation::passing_details(std::size_t mover) const {
    if (mover >= fleet_.movers.size())
        throw std::out_of_range("Mover index");
    return passing_.details(mover);
}
std::size_t Simulation::corridor_recovering() const {
    return traffic_.recovering();
}
std::optional<Vec2> Simulation::corridor_retreat_target(std::size_t mover) const {
    if (mover >= fleet_.movers.size())
        throw std::out_of_range("Mover index");
    return traffic_.retreat_target(mover);
}
void Simulation::tick() {
    if (!running())
        return;
    if (ticks_ >= finishing_tick()) {
        state_ = RunState::finished;
        return;
    }
    ++ticks_;
    for (auto &m : fleet_.movers)
        m.previous_position = m.body.position;
    // One product at most per `generation_seconds`, on the first step of each such period.
    if (workload_ && (ticks_ - 1) % step_.generation == 0)
        production_.generate(fleet_.movers.size(), ticks_);
    if ((ticks_ - 1) % step_.heatmap_period == 0)
        floor_.update_heatmap(fleet_.movers, motion_.heatmap);
    auto goals_now = goals();
    goals_now.coordinate_parking();
    motion_step_.run(goals_now, production_);
    production_.update(goals_now);
    turn_shuttle();
    // Observe the completed tick, at the same point as the batch benchmark.
    stalls_.observe(fleet_, step_, ticks_, log_);
    make_way_.update(goals_now, production_.products(), shuttle_, stalls_);
    for (auto &mover : fleet_.movers) {
        if (waiting_for_progress(mover, motion_.steps_per_second)) {
            ++mover.current_wait_ticks;
            ++mover.total_wait_ticks;
        } else {
            mover.current_wait_ticks = 0;
        }
    }
    if (ticks_ >= finishing_tick())
        state_ = RunState::finished;
}
void Simulation::dump(const std::filesystem::path &directory) const {
    using Json = nlohmann::json;
    std::filesystem::create_directories(directory);
    Json data{{"blueprint", blueprint_.name},
              {"ticks", ticks_},
              {"seconds", time()},
              {"stepsPerSecond", motion_.steps_per_second},
              {"completed", production_.completed()},
              {"contactTicks", motion_step_.contact_ticks()},
              {"collisions", motion_step_.collisions()},
              {"safetyStops", motion_step_.safety_stops()},
              {"safetyStopTicks", motion_step_.safety_stop_ticks()},
              {"movers", Json::array()},
              {"producers", Json::array()},
              {"products", Json::array()}};
    for (const auto &m : fleet_.movers)
        data["movers"].push_back({{"id", m.definition.id},
                                  {"distance", m.distance},
                                  {"idleTicks", m.idle_ticks},
                                  {"transportTicks", m.transport_ticks},
                                  {"interactions", m.interactions},
                                  {"blocked", m.held}});
    for (const auto &p : production_.producers())
        data["producers"].push_back({{"id", p.definition.id},
                                     {"interactions", p.interactions},
                                     {"processingTicks", p.processing_ticks},
                                     {"idleTicks", p.idle_ticks},
                                     {"queue", p.queue},
                                     {"blocked", p.blocked}});
    auto record = [&](const Product &p) {
        data["products"].push_back(
            {{"id", p.id},
             {"kind", p.kind == ProductKind::trimmer ? "Trimmer" : "TrimmerPersonalized"},
             {"step", p.step},
             {"state", int(p.state)},
             {"created", p.created},
             {"finished", p.finished},
             {"transportTicks", p.transport_ticks},
             {"processingTicks", p.processing_ticks},
             {"distance", p.distance}});
    };
    for (const auto &p : production_.completed_products())
        record(p);
    for (const auto &p : production_.products())
        record(p);
    std::ofstream out(directory / "summary.json");
    out << data.dump(2) << '\n';
    if (!out)
        throw std::runtime_error("Cannot write simulation summary: " + directory.string());
}
Simulation::Simulation(const Simulation &other) = default;
Simulation &Simulation::operator=(const Simulation &other) = default;
Simulation::Simulation(Simulation &&other) noexcept = default;
Simulation &Simulation::operator=(Simulation &&other) noexcept = default;
Simulation::~Simulation() = default;
const Blueprint &Simulation::blueprint() const {
    return blueprint_;
}
const std::vector<Mover> &Simulation::movers() const {
    return fleet_.movers;
}
const std::vector<Producer> &Simulation::producers() const {
    return production_.producers();
}
const std::vector<Product> &Simulation::products() const {
    return production_.products();
}
const kinetra::WeightedGrid &Simulation::grid() const {
    return floor_.grid();
}
std::span<const kinetra::Segment> Simulation::borders() const {
    return floor_.borders();
}
std::uint64_t Simulation::ticks() const {
    return ticks_;
}
std::uint64_t Simulation::completed() const {
    return production_.completed();
}
std::uint64_t Simulation::collisions() const {
    return motion_step_.collisions();
}
std::size_t Simulation::avoidance_limited() const {
    return motion_step_.avoidance_limited();
}
std::size_t Simulation::junction_count() const {
    return floor_.junction_count();
}
std::size_t Simulation::corridor_count() const {
    return floor_.corridor_count();
}
std::size_t Simulation::predictive_pairs() const {
    return passing_.pairs();
}
std::optional<StallDetails> Simulation::stall_details(std::size_t mover) const {
    return stalls_.details(mover);
}
const MotionSettings &Simulation::motion_settings() const {
    return motion_;
}
std::uint64_t Simulation::safety_stops() const {
    return motion_step_.safety_stops();
}
std::uint64_t Simulation::safety_stop_ticks() const {
    return motion_step_.safety_stop_ticks();
}
std::uint64_t Simulation::contact_ticks() const {
    return motion_step_.contact_ticks();
}
std::uint32_t Simulation::seed() const {
    return seed_;
}
void Simulation::record_events(bool enabled) {
    log_.record(enabled);
}
bool Simulation::recording_events() const {
    return log_.recording();
}
void Simulation::diagnose_forces(bool enabled) {
    motion_step_.diagnose_forces(enabled);
}
bool Simulation::diagnosing_forces() const {
    return motion_step_.diagnosing_forces();
}
void Simulation::record_aids(AidedMovers movers, std::optional<std::size_t> selected) {
    motion_step_.record_aids(movers, selected);
}
const MoverAids *Simulation::aids(std::size_t index) const {
    return motion_step_.aids(index);
}
std::span<const SimulationEvent> Simulation::events() const {
    return log_.events();
}
double Simulation::interpolation() const {
    return running() ? run_.interpolation() : 1.0;
}
RunState Simulation::state() const {
    return state_;
}
bool Simulation::running() const {
    return state_ == RunState::running;
}
bool Simulation::workload() const {
    return workload_;
}
void Simulation::set_workload(bool enabled) {
    workload_ = enabled;
}
unsigned Simulation::updates_per_second() const {
    return ups_;
}
} // namespace i4sim
