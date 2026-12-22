#include "evo/rules.h"

#include "kinetra_lab/arguments.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace evo {
namespace {

constexpr std::size_t food_steps = 26, mutation_steps = 26,
                      hunter_steps = static_cast<std::size_t>(most_night_hunters) + 2;
constexpr std::array<std::string_view, live_rules.size()> names{"food", "mutation", "hunters", "speed"};
constexpr std::string_view automatic = "auto";

bool within(float value, float most) {
    return std::isfinite(value) && value >= 0 && value <= most;
}

}

float rule_of(const WorldRules &rules, LiveRule rule) {
    switch (rule) {
    case LiveRule::food:
        return rules.food_share;
    case LiveRule::mutation:
        return rules.mutation_chance;
    case LiveRule::hunters:
        return rules.night_hunters ? static_cast<float>(*rules.night_hunters) : automatic_hunters;
    case LiveRule::speed:
        break;
    }
    return 1;
}

WorldRules with_rule(WorldRules rules, LiveRule rule, float value) {
    switch (rule) {
    case LiveRule::food:
        rules.food_share = value;
        break;
    case LiveRule::mutation:
        rules.mutation_chance = value;
        break;
    case LiveRule::hunters:
        rules.night_hunters =
            value == automatic_hunters ? std::nullopt : std::optional{static_cast<int>(value)};
        break;
    case LiveRule::speed:
        break;
    }
    return rules;
}

void check_rules(const WorldRules &rules, const WorldRules &own) {
    if (!within(rules.food_share, most_food_share))
        throw std::invalid_argument("food takes a share of the world's own growth from 0 to 2.5");
    if (rules.mutation_chance != own.mutation_chance && !within(rules.mutation_chance, most_mutation_chance))
        throw std::invalid_argument("mutation takes a chance from 0 to 0.25");
    if (rules.night_hunters && rules.night_hunters != own.night_hunters &&
        (*rules.night_hunters < 0 || *rules.night_hunters > most_night_hunters))
        throw std::invalid_argument("hunters takes auto or a whole number from 0 to 8");
}

std::string_view rule_name(LiveRule rule) {
    return names.at(static_cast<std::size_t>(rule));
}

std::optional<LiveRule> rule_named(std::string_view name) {
    for (const auto rule : live_rules)
        if (rule_name(rule) == name)
            return rule;
    return std::nullopt;
}

std::size_t rule_steps(LiveRule rule) {
    switch (rule) {
    case LiveRule::food:
        return food_steps;
    case LiveRule::mutation:
        return mutation_steps;
    case LiveRule::hunters:
        return hunter_steps;
    case LiveRule::speed:
        break;
    }
    return run_speeds.size();
}

float rule_at(LiveRule rule, std::size_t step) {
    const auto last = rule_steps(rule) - 1;
    const auto at = static_cast<float>(std::min(step, last));
    switch (rule) {
    case LiveRule::food:
        return at / 10;
    case LiveRule::mutation:
        return at / 100;
    case LiveRule::hunters:
        return automatic_hunters + at;
    case LiveRule::speed:
        break;
    }
    return static_cast<float>(run_speeds[std::min(step, last)]);
}

std::size_t rule_step(LiveRule rule, float value) {
    std::size_t nearest = 0;
    for (std::size_t step = 1; step < rule_steps(rule); ++step)
        if (std::abs(rule_at(rule, step) - value) < std::abs(rule_at(rule, nearest) - value))
            nearest = step;
    return nearest;
}

std::string number_word(float value) {
    std::array<char, 32> digits{};
    const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), value).ptr;
    return {digits.data(), end};
}

float number_of_word(std::string_view word) {
    const auto message = "not a number: " + std::string(word);
    const auto value = kinetra_lab::number_argument<float>(word, message);
    if (!std::isfinite(value))
        throw std::invalid_argument(message);
    return value;
}

std::string rule_word(LiveRule rule, float value) {
    return rule == LiveRule::hunters && value == automatic_hunters ? std::string(automatic)
                                                                   : number_word(value);
}

float rule_value(LiveRule rule, std::string_view word) {
    if (rule == LiveRule::hunters && word == automatic)
        return automatic_hunters;
    const auto value = number_of_word(word);
    constexpr float most_pack = 1000;
    if (rule == LiveRule::hunters &&
        !(value >= 0 && value <= most_pack && static_cast<float>(static_cast<int>(value)) == value))
        throw std::invalid_argument("hunters takes auto or a whole number from 0 to 8");
    return value;
}

}
