#include "dotio/agent.h"

#include <kinetra/control/value.h>
#include <kinetra/simulation/math.h>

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

kinetra::Vec2 stick(kinetra::Vec2 wanted) {
    const auto held = kinetra::limited(wanted, 1);
    return {command_part(held.x), command_part(held.y)};
}

kinetra::Vec2 away_from(kinetra::Vec2 offset) {
    return kinetra::length(offset) > 0 ? kinetra::normalized(offset) : kinetra::Vec2{};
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
        if (distance > weights.shot_range)
            continue;
        const auto time = kinetra::intercept_time(
            position - me, velocity, float(player.at("bolt_speed").number()), equal_speed_tolerance);
        if (time && (!soonest || *time < *soonest)) {
            soonest = time;
            aim = position + velocity * (*time * weights.aim_lead);
        }
    }

    AgentTurn turn;
    const auto wanted = push * weights.urgency;
    if (kinetra::length(wanted) >= weights.calm)
        turn.go = stick(wanted);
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
