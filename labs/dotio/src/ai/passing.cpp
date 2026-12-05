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
/// Passing geometry in legacy pixels, for enemies of radius 20: the gap kept between two
/// passing enemies and before a destination, how far past the midpoint the exits lie, the
/// extra room along the line a plan needs, and the clearance added to each footprint.
constexpr float passing_gap = 6, passing_exit_offset = 12, passing_formation_room = 24, passing_clearance = 2;
/// Distance from a lane target within which an enemy has reached it, in legacy pixels.
constexpr float passing_arrival = 15;
/// Share of the top speed below which an enemy at a lane target counts as standing there.
constexpr float passing_stop_fraction = 0.25f;
/// Share of the distance of one update at the top speed by which the participants of a plan
/// must come closer to their targets, together, to count as progressing.
constexpr float passing_progress_fraction = 0.05f;
/// Updates over which conflicts are predicted (one second at 60 Hz), and between two
/// predicted positions of another mover in the lane guard.
constexpr int passing_horizon = 60, passing_sample_updates = 4;
/// Updates the lane ahead of a waiting enemy stays clear before it moves on; the longest
/// wait and stretch without progress; and the pause before a pair whose plan failed may
/// plan again.
constexpr std::uint64_t passing_resume = 20, passing_timeout = 240, passing_retry = 60;

/// Whether `enemy` follows its route in its current state, so it can join a passing plan.
bool follows_route(const Enemy &enemy, WanderMode wander) {
    return enemy.is<Pursue>() || enemy.is<Recover>() || (enemy.is<Wander>() && wander == WanderMode::path);
}
} // namespace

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
    // The plans that ended decide who plans again; the log only gets a copy.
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
    // Enemies that cannot move pass nobody.
    if (!(force > 0)) {
        end(enemies, grid, true);
        return;
    }
    // A constant push settles at four times its size per update: the top speed.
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
    // One mover per pool slot, so plans keep their indices while slots fill and empty, and
    // the player after them as a mover that never joins a plan.
    const std::size_t slots = enemies.get_size();
    // A kill empties a slot after one passing step and a spawn can refill it before the next,
    // so the coordinator never sees it empty: a new lifetime in a slot ends the slot's plan.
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
        if (!enemy.is_active) {
            mover.state = kinetra::PassingMoverState::absent; // The default body is valid.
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
        // An enemy whose plan ended resumes its trip on a route from where it stands; without
        // one its trip ends.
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
} // namespace dotio
