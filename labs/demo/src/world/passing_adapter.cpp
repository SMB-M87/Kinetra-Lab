#include "demo/world/passing_adapter.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace demo {
using namespace kinetra;
namespace {
/// Passing geometry in world units, for agents of 0.3 to 0.55 units: the gap kept between
/// two passing agents and before a goal, how far past the midpoint the exits lie, and the
/// extra room along the line a plan needs for both lane changes.
constexpr float passing_gap = 0.15f, passing_exit_offset = 0.3f, passing_formation_room = 0.6f;
/// Distance from a lane target, in world units, within which an agent has reached it.
constexpr float passing_arrival_distance = 0.3f;
/// Share of the top speed below which an agent at a lane target counts as standing there.
/// Steering slows down within slow_radius, so an agent passes this well before it stops.
constexpr float passing_stop_fraction = 0.25f;
/// Share of the distance of one tick at the speed limit by which the participants of a plan
/// must come closer to their targets, together, to count as progressing. With the rules in
/// seconds (NumericsSettings::rules_in_seconds) the tick is reference_tick_seconds at every
/// tick rate, so the distance stays the same.
constexpr float passing_progress_fraction = 0.05f;
/// Ticks between two predicted positions of another mover in the lane guard; with the rules
/// in seconds, the seconds of that many reference ticks, rounded to whole ticks of the run.
constexpr int passing_sample_ticks = 4;
constexpr double passing_sample_seconds = passing_sample_ticks * double(reference_tick_seconds);
/// Seconds the lane ahead of a waiting agent stays clear before it drives on; the longest
/// wait and the longest stretch without progress; and the pause before a pair whose plan
/// failed may plan again.
constexpr float passing_resume_seconds = 0.33f, passing_timeout_seconds = 4, passing_retry_seconds = 1;
} // namespace

void PassingAdapter::translate(Vec2 offset) {
    coordinator_.translate(offset);
    const auto move = [&](Vec2 &point) {
        // A zero component keeps its axis bit for bit, as the coordinator does.
        if (offset.x != 0)
            point.x += offset.x;
        if (offset.y != 0)
            point.y += offset.y;
    };
    for (auto &event : events_)
        for (auto &lane : event.lanes) {
            move(lane.entry);
            move(lane.exit);
        }
}

PassingCoordination passing_coordination(const MotionTuning &motion, float dt, float scale) {
    // The coordinator counts in ticks: speeds become world units per tick.
    const float speed = motion.max_speed * dt;
    const double ticks_per_second = 1.0 / dt;
    // The two rules that counted in ticks. In seconds, each keeps its value at the reference
    // tick: at 120 ticks per second the same numbers, bit for bit.
    const bool in_seconds = motion.numerics.rules_in_seconds;
    const int sample_ticks = in_seconds ? static_cast<int>(ticks_in(passing_sample_seconds, ticks_per_second))
                                        : passing_sample_ticks;
    const float progress_tick = in_seconds ? reference_tick_seconds : dt;
    return {.margins = {passing_gap * scale, passing_exit_offset * scale, passing_formation_room * scale},
            .prediction = {speed, motion.max_acceleration * dt * dt,
                           static_cast<int>(std::ceil(motion.horizon / dt)), sample_ticks},
            .clearance = {motion.clearance, motion.clearance},
            .arrival_distance = passing_arrival_distance * scale,
            .stop_speed = speed * passing_stop_fraction,
            .resume_steps = ticks_in(passing_resume_seconds, ticks_per_second),
            .timeout_steps = ticks_in(passing_timeout_seconds, ticks_per_second),
            .retry_steps = ticks_in(passing_retry_seconds, ticks_per_second),
            .progress_distance = motion.max_speed * progress_tick * passing_progress_fraction};
}

void PassingAdapter::replan_after(std::span<const PassingEvent> events, std::span<Agent> agents) const {
    for (const auto &event : events)
        if (event.kind == PassingEventKind::ended)
            for (auto mover : event.movers)
                for (auto &agent : agents)
                    if (mover < movers_.size() && agent.body() == movers_[mover])
                        agent.invalidate_route();
}

void PassingAdapter::set(bool on, std::span<Agent> agents) {
    if (on_ && !on)
        end(agents);
    on_ = on;
}

void PassingAdapter::cancel(BodyHandle body, std::span<Agent> agents) {
    // A mover that was not in the last step is in no plan.
    for (std::size_t mover = 0; mover < movers_.size(); ++mover)
        if (movers_[mover] == body) {
            replan_after(coordinator_.cancel(mover), agents);
            return;
        }
}

void PassingAdapter::end(std::span<Agent> agents) {
    replan_after(coordinator_.clear(), agents);
    movers_.clear();
}

void PassingAdapter::run(TickContext &tick) {
    // The ShowcaseRunner clears the last tick's events first; with SHOWCASE RUNNER switched off
    // (Simulation::tick_systems) this keeps them the last tick's while passing is off.
    if (!on_) {
        events_.clear();
        return;
    }
    const float dt = tick.dt;
    const auto &agents = tick.agents;
    auto &targets = tick.targets;
    const PassingCoordination settings = passing_coordination(tick.tuning.motion, dt, tick.length_scale);
    // Every moving body takes part: the player and the props as movers that never join a
    // plan, standing while slow, and sleeping agents as standing ones.
    const BodyStore &store = tick.bodies;
    movers_.assign(store.movers().begin(), store.movers().end());
    std::vector<PassingMover> movers(store.moving_count());
    for (std::size_t id = 0; id < store.moving_count(); ++id) {
        auto &mover = movers[id];
        mover.body = tick.snapshot.bodies[id];
        mover.body.velocity = mover.body.velocity * dt;
        mover.state = length(mover.body.velocity) < settings.stop_speed ? PassingMoverState::standing
                                                                        : PassingMoverState::busy;
    }
    for (std::size_t i = 0; i < agents.size(); ++i) {
        const auto &agent = agents[i];
        auto &mover = movers[store.mover_index(agent.body())];
        mover.destination = agent.goal();
        if (!agent.active()) {
            mover.state = PassingMoverState::standing;
            continue;
        }
        // Only commanded travel passes: a wanderer's next leg is too short and too random
        // for an agreement about lanes.
        mover.state = agent.wandering() ? PassingMoverState::busy : PassingMoverState::free;
        if (mover.state == PassingMoverState::free)
            mover.heading = normalized(targets[i] - mover.body.position);
    }
    const auto &terrain = tick.terrain;
    const auto &contact = store.world().contact_settings;
    const auto lanes_clear = [&terrain, &contact](std::size_t, Vec2 from, Vec2 to, Vec2 half_extents) {
        Body sweep;
        sweep.shape = Shape::box;
        sweep.position = from;
        sweep.half_extents = half_extents;
        for (auto index : terrain.loaded_near(swept_box_bounds(from, to, half_extents)))
            if (sweep_translation(sweep, to, terrain.loaded()[index], contact))
                return false;
        return true;
    };
    events_ = coordinator_.step(movers, settings, lanes_clear);
    replan_after(events_, tick.agents);
    for (std::size_t i = 0; i < agents.size(); ++i)
        if (const auto target = coordinator_.target(store.mover_index(agents[i].body())))
            targets[i] = target->point;
}
} // namespace demo
