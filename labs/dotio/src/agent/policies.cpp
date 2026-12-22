#include "dotio/agent.h"

#include <kinetra/control/value.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace dotio {

namespace {

constexpr float smallest_command = 1e-6f;
constexpr float equal_speed_tolerance = 1e-4f;

kinetra::Vec2 point_of(const kinetra::ControlValue &body) {
    return {float(body.at("x").number()), float(body.at("y").number())};
}

kinetra::Vec2 velocity_of(const kinetra::ControlValue &body) {
    return {float(body.at("vx").number()), float(body.at("vy").number())};
}

float command_part(float value) {
    if (!std::isfinite(value) || std::abs(value) < smallest_command)
        return 0;
    return std::clamp(value, -1.f, 1.f);
}

kinetra::Vec2 stick_square(kinetra::Vec2 wanted) {
    return {command_part(wanted.x), command_part(wanted.y)};
}

kinetra::Vec2 stick(kinetra::Vec2 wanted) {
    const auto held = kinetra::limited(wanted, 1);
    return {command_part(held.x), command_part(held.y)};
}

float number_or(const kinetra::ControlValue &body, std::string_view key, float otherwise) {
    const auto *found = body.find(key);
    return found ? float(found->number()) : otherwise;
}

float missing_part(const kinetra::ControlValue &player, std::string_view key, std::string_view most) {
    const auto full = number_or(player, most, 0);
    return full > 0 ? 1 - number_or(player, key, full) / full : 0.f;
}

bool in_sight(const kinetra::ControlValue &enemy) {
    const auto *sight = enemy.find("sight");
    return !sight || sight->boolean();
}

bool watches(const kinetra::ControlValue &enemy) {
    const auto *frozen = enemy.find("frozen");
    return in_sight(enemy) && !(frozen && frozen->boolean());
}

kinetra::Vec2 away_from(kinetra::Vec2 offset) {
    return kinetra::length(offset) > 0 ? kinetra::normalized(offset) : kinetra::Vec2{};
}

struct Run {
    kinetra::Vec2 from{};
    kinetra::Vec2 velocity{};
};

Run run_towards(const kinetra::ControlValue &player, kinetra::Vec2 go) {
    const auto velocity = go * float(player.at("top_speed").number());
    const auto settling = float(player.at("settle_ticks").number());
    return {.from = point_of(player) + (velocity_of(player) - velocity) * settling, .velocity = velocity};
}

float danger_of(const kinetra::ControlValue &seen, const Run &run, const RuleWeights &weights) {
    const auto radius = float(seen.at("player").at("radius").number()) + weights.path_margin;
    float danger = 0;
    for (const auto &arrow : seen.at("arrows").array()) {
        const auto start = point_of(arrow);
        const auto end = start + (velocity_of(arrow) - run.velocity) * weights.path_ticks;
        if (const auto met = kinetra::segment_circle(start, end, run.from, radius))
            danger += 1 - *met;
    }
    return danger;
}

kinetra::Vec2 safest(const kinetra::ControlValue &seen, const RuleWeights &weights, kinetra::Vec2 wanted) {
    const auto &player = seen.at("player");
    const auto me = point_of(player);
    const auto worth = [&](kinetra::Vec2 direction) {
        return kinetra::dot(wanted, direction) -
               weights.path_push * danger_of(seen, run_towards(player, direction), weights);
    };
    auto best = wanted;
    auto most = worth(wanted);
    const auto consider = [&](kinetra::Vec2 direction, kinetra::Vec2 go) {
        if (const auto value = worth(direction); value > most) {
            most = value;
            best = go;
        }
    };
    consider({}, {});
    for (const auto &spot : seen.at("spots").array()) {
        const auto direction = away_from(point_of(spot) - me);
        consider(direction, direction / std::max(std::abs(direction.x), std::abs(direction.y)));
    }
    return best;
}

std::string pair_line(std::string_view command, kinetra::Vec2 value) {
    return std::string(command) + ' ' + decimal_text(value.x) + ' ' + decimal_text(value.y);
}

}

std::string decimal_text(float value) {
    std::array<char, 32> text{};
    const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{})
        throw std::invalid_argument("a number has no decimal text");
    return {text.data(), end};
}

RuleWeights read_rule_weights(std::string_view json) {
    const auto value = kinetra::parse_json(json);
    RuleWeights weights;
    for (const auto &field : value.object()) {
        const auto known =
            std::find_if(rule_weight_fields.begin(), rule_weight_fields.end(),
                         [&field](const RuleWeightField &each) { return each.name == field.key; });
        if (known == rule_weight_fields.end())
            throw std::invalid_argument("unknown rule weight: " + field.key);
        const auto number = field.value.number();
        if (!std::isfinite(number))
            throw std::invalid_argument("rule weight is not a number: " + field.key);
        weights.*(known->member) = float(number);
    }
    for (const auto &each : rule_weight_fields)
        if (!value.find(each.name))
            throw std::invalid_argument("missing rule weight: " + std::string(each.name));
    return weights;
}

std::string rule_weights_text(const RuleWeights &weights) {
    kinetra::ControlObject fields;
    for (const auto &each : rule_weight_fields)
        fields.push_back({std::string(each.name), weights.*(each.member)});
    return kinetra::to_json(kinetra::ControlValue(std::move(fields)));
}

std::string rule_weights_file(const RuleWeights &weights) {
    std::string text = "{";
    for (const auto &each : rule_weight_fields) {
        text += text.size() == 1 ? "\n" : ",\n";
        text += "    \"" + std::string(each.name) + "\": " + decimal_text(weights.*(each.member));
    }
    return text + "\n}\n";
}

AgentPolicy parse_agent_policy(std::string_view word) {
    if (word == "idle")
        return AgentPolicy::idle;
    if (word == "flee")
        return AgentPolicy::flee;
    if (word == "rules")
        return AgentPolicy::rules;
    throw std::invalid_argument("Unknown policy: " + std::string(word) + " (idle, flee or rules)");
}

std::string_view agent_policy_word(AgentPolicy policy) {
    switch (policy) {
    case AgentPolicy::idle:
        return "idle";
    case AgentPolicy::flee:
        return "flee";
    case AgentPolicy::rules:
        return "rules";
    }
    throw std::invalid_argument("Unknown policy");
}

AgentTurn flee_turn(const kinetra::ControlValue &seen) {
    const auto me = point_of(seen.at("player"));
    std::optional<kinetra::Vec2> nearest;
    float closest = std::numeric_limits<float>::max();
    for (const auto *group : {&seen.at("enemies"), &seen.at("arrows")})
        for (const auto &each : group->array()) {
            const auto position = point_of(each);
            if (const auto distance = kinetra::distance(me, position); distance < closest) {
                closest = distance;
                nearest = position;
            }
        }
    if (!nearest)
        return {};
    return {.go = stick(away_from(me - *nearest)), .shoot = std::nullopt};
}

AgentTurn rule_turn(const kinetra::ControlValue &seen, const RuleWeights &weights, kinetra::Vec2 previous) {
    const auto &player = seen.at("player");
    const auto me = point_of(player);
    const auto moving = velocity_of(player);
    kinetra::Vec2 push = previous * weights.momentum;

    for (const auto &arrow : seen.at("arrows").array()) {
        const auto offset = me - point_of(arrow);
        const auto distance = kinetra::length(offset);
        if (distance <= 0 || distance > weights.arrow_reach)
            continue;
        const auto relative = velocity_of(arrow) - moving;
        const auto away = kinetra::normalized(offset);
        const auto closing = kinetra::dot(relative, away);
        if (closing <= 0)
            continue;
        auto side = kinetra::perpendicular(away_from(relative));
        if (kinetra::dot(side, offset) < 0)
            side = -side;
        const auto direction = kinetra::lerp(away, side, weights.arrow_side);
        push += direction * (weights.arrow_push * (1 + weights.arrow_closing * closing) / distance);
    }

    if (const auto *walls = seen.find("walls"))
        for (const auto &wall : walls->array()) {
            const auto offset = me - point_of(wall);
            const auto distance = kinetra::length(offset);
            if (distance > 0 && distance <= weights.wall_reach)
                push += kinetra::normalized(offset) * (weights.wall_push / distance);
        }

    if (const auto *spots = seen.find("spots")) {
        const auto &enemies = seen.at("enemies").array();
        const auto watched = float(std::count_if(enemies.begin(), enemies.end(), watches));
        const auto cover = weights.cover_push + weights.cover_low * missing_part(player, "mana", "max_mana");
        for (const auto &spot : spots->array())
            if (watched > 0)
                push += away_from(point_of(spot) - me) *
                        (cover * (watched - float(spot.at("watchers").number())) / watched);
    }

    const auto mana = number_or(player, "mana", weights.mana_reserve);
    const auto hurt = missing_part(player, "health", "max_health");
    std::optional<float> soonest;
    kinetra::Vec2 aim{};
    for (const auto &enemy : seen.at("enemies").array()) {
        const auto position = point_of(enemy);
        const auto velocity = velocity_of(enemy);
        const auto offset = me - position;
        const auto distance = kinetra::length(offset);
        if (distance > 0 && distance <= weights.crowd_reach)
            push += kinetra::normalized(offset) * weights.crowd_push;
        if (distance > 0 && distance <= weights.enemy_reach) {
            const bool kamikaze = enemy.at("state").text() == "KAMIKAZE";
            const auto strength = weights.enemy_push + (kamikaze ? weights.kamikaze_push : 0.f);
            push += kinetra::normalized(offset) * (strength / distance);
        }
        if (distance > 0 && enemy.at("state").text() == "RECOVER")
            push -= kinetra::normalized(offset) * (weights.recover_pull * hurt / distance);
        const auto hits = number_or(enemy, "hits", 1);
        if (distance > (in_sight(enemy) ? weights.shot_range : weights.blind_range) ||
            (hits > 1 && mana < weights.mana_reserve))
            continue;
        const auto time = kinetra::intercept_time(
            position - me, velocity, float(player.at("bolt_speed").number()), equal_speed_tolerance);
        if (!time)
            continue;
        const auto wait = *time * (1 + weights.wounded_first * (hits - 1));
        if (!soonest || wait < *soonest) {
            soonest = wait;
            aim = position + velocity * (*time * weights.aim_lead);
        }
    }

    AgentTurn turn;
    const auto wanted = push * weights.urgency;
    if (kinetra::length(wanted) >= weights.calm)
        turn.go = stick(wanted);
    if (weights.path_push > 0 && seen.find("spots") && player.find("top_speed"))
        turn.go = stick_square(safest(seen, weights, turn.go));
    if (soonest)
        turn.shoot = aim;
    return turn;
}

std::vector<std::string> turn_lines(const AgentTurn &turn, const std::optional<AgentTurn> &held) {
    std::vector<std::string> lines;
    if (held ? held->go != turn.go : turn.go != kinetra::Vec2{})
        lines.push_back(pair_line("go", turn.go));
    if (turn.shoot && (!held || held->shoot != turn.shoot))
        lines.push_back(pair_line("shoot", *turn.shoot));
    if (!turn.shoot && held && held->shoot)
        lines.emplace_back("cease");
    return lines;
}

kinetra::EpisodePolicyFactory agent_policy(AgentPolicy policy, const RuleWeights &weights) {
    return [policy, weights](std::uint64_t) -> kinetra::EpisodePolicy {
        return [policy, weights, viewed = false,
                held = std::optional<AgentTurn>{}](kinetra::EpisodeChannel &channel) mutable {
            if (!viewed) {
                channel.ask("view " + std::string(agent_view));
                viewed = true;
            }
            if (policy == AgentPolicy::idle)
                return;
            const auto answer = channel.ask("observe");
            const auto &seen = answer.at("data");
            const auto turn = policy == AgentPolicy::flee
                                  ? flee_turn(seen)
                                  : rule_turn(seen, weights, held ? held->go : kinetra::Vec2{});
            for (const auto &line : turn_lines(turn, held))
                channel.ask(line);
            held = turn;
        };
    };
}

}
