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
constexpr float passing_gap = 0.15f, passing_exit_offset = 0.3f, passing_formation_room = 0.6f;
constexpr float passing_arrival_distance = 0.3f;
constexpr float passing_stop_fraction = 0.25f;
constexpr float passing_progress_fraction = 0.05f;
constexpr int passing_sample_ticks = 4;
constexpr double passing_sample_seconds = passing_sample_ticks * double(reference_tick_seconds);
constexpr float passing_resume_seconds = 0.33f, passing_timeout_seconds = 4, passing_retry_seconds = 1;
}

void PassingAdapter::translate(Vec2 offset) {
    coordinator_.translate(offset);
    const auto move = [&](Vec2 &point) {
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
    const float speed = motion.max_speed * dt;
    const double ticks_per_second = 1.0 / dt;
    const int sample_ticks = static_cast<int>(ticks_in(passing_sample_seconds, ticks_per_second));
    return {.margins = {passing_gap * scale, passing_exit_offset * scale, passing_formation_room * scale},
            .prediction = {speed, motion.max_acceleration * dt * dt,
                           static_cast<int>(std::ceil(motion.horizon / dt)), sample_ticks},
            .clearance = {motion.clearance, motion.clearance},
            .arrival_distance = passing_arrival_distance * scale,
            .stop_speed = speed * passing_stop_fraction,
            .resume_steps = ticks_in(passing_resume_seconds, ticks_per_second),
            .timeout_steps = ticks_in(passing_timeout_seconds, ticks_per_second),
            .retry_steps = ticks_in(passing_retry_seconds, ticks_per_second),
            .progress_distance = motion.max_speed * reference_tick_seconds * passing_progress_fraction};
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
    if (!on_) {
        events_.clear();
        return;
    }
    const float dt = tick.dt;
    const auto &agents = tick.agents;
    auto &targets = tick.targets;
    const PassingCoordination settings = passing_coordination(tick.tuning.motion, dt, tick.length_scale);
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
}
