#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace evo {

enum class LiveRule : std::uint8_t { food, mutation, hunters, speed };
inline constexpr std::array<LiveRule, 4> live_rules{LiveRule::food, LiveRule::mutation, LiveRule::hunters,
                                                    LiveRule::speed};

inline constexpr float most_food_share = 2.5f, most_mutation_chance = 0.25f;
inline constexpr int most_night_hunters = 8;
inline constexpr float automatic_hunters = -1;
inline constexpr std::array<double, 7> run_speeds{0.125, 0.25, 0.5, 1, 2, 4, 8};

struct WorldRules {
    float food_share{1};
    float mutation_chance{};
    std::optional<int> night_hunters{};
    friend bool operator==(const WorldRules &, const WorldRules &) = default;
};

float rule_of(const WorldRules &rules, LiveRule rule);
WorldRules with_rule(WorldRules rules, LiveRule rule, float value);
void check_rules(const WorldRules &rules, const WorldRules &own);

std::string_view rule_name(LiveRule rule);
std::optional<LiveRule> rule_named(std::string_view name);

std::size_t rule_steps(LiveRule rule);
float rule_at(LiveRule rule, std::size_t step);
std::size_t rule_step(LiveRule rule, float value);

std::string number_word(float value);
float number_of_word(std::string_view word);
std::string rule_word(LiveRule rule, float value);
float rule_value(LiveRule rule, std::string_view word);

}
