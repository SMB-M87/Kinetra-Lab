#include "dotio/agent.h"
#include "dotio/control.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/value.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dotio {

namespace {

constexpr float equal_speed_tolerance = 1e-4f;

void send(kinetra::EpisodeChannel &channel, const AgentTurn &turn, std::optional<AgentTurn> &held) {
    for (const auto &line : turn_lines(turn, held))
        channel.ask(line);
    held = turn;
}

kinetra::ControlValue observed(const kinetra::EpisodeChannel &channel) {
    return channel.query("observe");
}

bool over(const kinetra::ControlValue &seen) {
    return seen.at("round").at("over").boolean();
}

double part(const kinetra::ControlValue &player, std::string_view key, std::string_view most) {
    return player.at(key).number() / player.at(most).number();
}

double played_worth(const kinetra::EpisodeChannel &channel, const kinetra::ControlValue &before,
                    const AgentTurn &first, const RuleWeights &weights, std::optional<AgentTurn> held,
                    const LookAhead &look, std::uint64_t dice) {
    const auto branch = channel.branch(dice);
    const auto start = branch->tick();
    const auto end = start + look.horizon_ticks;
    send(*branch, first, held);
    branch->ask("step " + std::to_string(std::min(look.hold_ticks, look.horizon_ticks)));
    auto seen = observed(*branch);
    while (branch->tick() < end && !over(seen)) {
        send(*branch, rule_turn(seen, weights, held->go), held);
        branch->ask("step " + std::to_string(std::min(agent_decision_ticks, end - branch->tick())));
        seen = observed(*branch);
    }
    return branch_worth(before, seen, branch->tick() - start, look);
}

}

std::vector<kinetra::Vec2> tried_moves() {
    std::vector<kinetra::Vec2> moves{{}};
    for (const auto direction : observed_directions())
        moves.push_back(direction / std::max(std::abs(direction.x), std::abs(direction.y)));
    return moves;
}

std::vector<kinetra::Vec2> tried_shots(const kinetra::ControlValue &seen, std::size_t most) {
    const auto &player = seen.at("player");
    const auto body = [](const kinetra::ControlValue &each, std::string_view x, std::string_view y) {
        return kinetra::Vec2{float(each.at(x).number()), float(each.at(y).number())};
    };
    const auto me = body(player, "x", "y");
    std::vector<std::pair<float, kinetra::Vec2>> shots;
    for (const auto &enemy : seen.at("enemies").array()) {
        if (!enemy.at("sight").boolean())
            continue;
        const auto position = body(enemy, "x", "y");
        const auto velocity = body(enemy, "vx", "vy");
        if (const auto time =
                kinetra::intercept_time(position - me, velocity, float(player.at("bolt_speed").number()),
                                        equal_speed_tolerance))
            shots.push_back({*time, position + velocity * *time});
    }
    std::stable_sort(shots.begin(), shots.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    std::vector<kinetra::Vec2> aims;
    for (std::size_t i = 0; i < std::min(most, shots.size()); ++i)
        aims.push_back(shots[i].second);
    return aims;
}

double branch_worth(const kinetra::ControlValue &before, const kinetra::ControlValue &after,
                    std::uint64_t ticks_survived, const LookAhead &look) {
    if (over(after))
        return look.death_cost * (double(ticks_survived) / double(look.horizon_ticks) - 1);
    const auto &player = after.at("player");
    const auto kills = after.at("round").at("kills").number() - before.at("round").at("kills").number();
    return 1 + look.health_worth * part(player, "health", "max_health") +
           look.mana_worth * part(player, "mana", "max_mana") + look.kill_worth * kills;
}

AgentTurn look_ahead_turn(const kinetra::EpisodeChannel &channel, const kinetra::ControlValue &seen,
                          const RuleWeights &weights, const std::optional<AgentTurn> &held,
                          const LookAhead &look, std::span<const std::uint64_t> dice) {
    if (dice.empty() || look.horizon_ticks == 0 || look.hold_ticks == 0)
        throw std::invalid_argument("looking ahead needs dice, a move of one tick or more and a horizon");
    const auto ruled = rule_turn(seen, weights, held ? held->go : kinetra::Vec2{});
    const auto worth = [&](const AgentTurn &turn) {
        double total = 0;
        for (const auto each : dice)
            total += played_worth(channel, seen, turn, weights, held, look, each);
        return total;
    };
    auto best = ruled;
    auto most = worth(ruled);
    const auto consider = [&](const AgentTurn &turn) {
        if (turn == ruled)
            return;
        if (const auto value = worth(turn); value > most) {
            most = value;
            best = turn;
        }
    };
    for (const auto move : tried_moves())
        consider({.go = move, .shoot = ruled.shoot});
    const auto go = best.go;
    if (ruled.shoot)
        consider({.go = go, .shoot = std::nullopt});
    for (const auto aim : tried_shots(seen, look.shots))
        consider({.go = go, .shoot = aim});
    return best;
}

kinetra::EpisodePolicyFactory agent_policy(AgentPolicy policy, const RuleWeights &weights,
                                           const LookAhead &look) {
    return [policy, weights, look](std::uint64_t seed) -> kinetra::EpisodePolicy {
        return [policy, weights, look, viewed = false, random = std::mt19937_64(seed),
                held = std::optional<AgentTurn>{}](kinetra::EpisodeChannel &channel) mutable {
            if (!viewed) {
                channel.ask("view " + std::string(agent_view));
                viewed = true;
            }
            if (policy == AgentPolicy::idle)
                return;
            const auto seen = observed(channel);
            if (policy == AgentPolicy::flee)
                return send(channel, flee_turn(seen), held);
            if (policy == AgentPolicy::rules)
                return send(channel, rule_turn(seen, weights, held ? held->go : kinetra::Vec2{}), held);
            std::vector<std::uint64_t> dice(look.dice);
            for (auto &each : dice)
                each = random();
            send(channel, look_ahead_turn(channel, seen, weights, held, look, dice), held);
        };
    };
}

}
