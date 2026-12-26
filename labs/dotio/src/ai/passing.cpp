#include "dotio/ai/passing.h"

#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace dotio {
namespace {
constexpr float passing_gap = 6, passing_exit_offset = 12, passing_formation_room = 24, passing_clearance = 2;
constexpr float passing_arrival = 15;
constexpr float passing_stop_fraction = 0.25f;
constexpr float passing_progress_fraction = 0.05f;
constexpr int passing_horizon = 60, passing_sample_updates = 4;
constexpr std::uint64_t passing_resume = 20, passing_timeout = 240, passing_retry = 60;

bool follows_route(const Enemy &enemy, WanderMode wander) {
    return enemy.is<Pursue>() || enemy.is<Recover>() || (enemy.is<Wander>() && wander == WanderMode::path);
}
}

void EnemyPassing::set(bool on, Tracker<Enemy> &enemies, const Grid &grid) {
    if (on_ && !on)
        end(enemies, grid, true);
    on_ = on;
}

void EnemyPassing::record(std::span<const kinetra::PassingEvent> events) {
    events_.clear();
    for (const auto &event : events)
        events_.add(event);
}

void EnemyPassing::end(Tracker<Enemy> &enemies, const Grid &grid, bool replan) {
    const auto events = coordinator_.clear();
    record(events);
    std::size_t slot = 0;
    for (auto &enemy : enemies) {
        enemy.passing_target.reset();
        if (replan)
            for (const auto &event : events)
                if ((event.movers[0] == slot || event.movers[1] == slot) && enemy.route.following())
                    enemy.route.follow(
                        enemy.smoothed(plan_route(grid, enemy.body.position, *enemy.route.goal())));
        ++slot;
    }
}

void EnemyPassing::step(Tracker<Enemy> &enemies, const Player &player, const Grid &grid,
                        const EnemyTuning &tuning, const DifficultySettings &settings) {
    const float force = std::max({tuning.wander_force, tuning.pursue_force, tuning.recover_force}) *
                        settings.movement_multiplier;
    if (!(force > 0)) {
        end(enemies, grid, true);
        return;
    }
    const float speed = 4 * force;
    const kinetra::PassingCoordination coordination{
        .margins = {passing_gap, passing_exit_offset, passing_formation_room},
        .prediction = {speed, force, passing_horizon, passing_sample_updates},
        .clearance = {passing_clearance, passing_clearance},
        .arrival_distance = passing_arrival,
        .stop_speed = speed * passing_stop_fraction,
        .resume_steps = passing_resume,
        .timeout_steps = passing_timeout,
        .retry_steps = passing_retry,
        .progress_distance = speed * passing_progress_fraction};
    const std::size_t slots = enemies.get_size();
    std::vector<kinetra::PassingEvent> events;
    std::size_t slot = 0;
    for (auto &enemy : enemies) {
        if (enemy.is_active && generations_[slot] != enemy.generation()) {
            const auto cancelled = coordinator_.cancel(slot);
            events.insert(events.end(), cancelled.begin(), cancelled.end());
        }
        generations_[slot++] = enemy.generation();
    }
    std::vector<kinetra::PassingMover> movers(slots + 1);
    slot = 0;
    for (auto &enemy : enemies) {
        auto &mover = movers[slot++];
        if (!enemy.is_active || enemy.hunter()) {
            mover.state = kinetra::PassingMoverState::absent;
            continue;
        }
        mover.body = enemy.body;
        mover.state = enemy.frozen ? kinetra::PassingMoverState::standing : kinetra::PassingMoverState::busy;
        if (!enemy.frozen && enemy.route.following() && follows_route(enemy, tuning.wander)) {
            mover.state = kinetra::PassingMoverState::free;
            mover.heading = kinetra::normalized(enemy.route.route().front() - enemy.body.position);
            mover.destination = *enemy.route.goal();
        }
    }
    auto &mover = movers[slots];
    mover.body = player.body;
    mover.state = kinetra::length(player.body.velocity) < coordination.stop_speed
                      ? kinetra::PassingMoverState::standing
                      : kinetra::PassingMoverState::busy;
    const auto stepped = coordinator_.step(
        movers, coordination, [&grid](std::size_t, kinetra::Vec2 from, kinetra::Vec2 to, kinetra::Vec2 half) {
            return grid.navigation().clear(from, to, half);
        });
    events.insert(events.end(), stepped.begin(), stepped.end());
    record(events);
    slot = 0;
    for (auto &enemy : enemies) {
        for (const auto &event : events)
            if (event.kind == kinetra::PassingEventKind::ended &&
                (event.movers[0] == slot || event.movers[1] == slot) && enemy.route.following())
                enemy.route.follow(
                    enemy.smoothed(plan_route(grid, enemy.body.position, *enemy.route.goal())));
        const auto target = coordinator_.target(slot);
        enemy.passing_target = target ? std::optional{target->point} : std::nullopt;
        ++slot;
    }
}
}
