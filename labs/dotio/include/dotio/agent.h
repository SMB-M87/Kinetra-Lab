#pragma once

#include "dotio/difficulty.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/value.h>
#include <kinetra/simulation/math.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

inline constexpr std::string_view agent_view = "1280 720";
inline constexpr std::uint64_t agent_decision_ticks = 6;
inline constexpr std::uint64_t agent_cap_seconds = std::uint64_t{20} * 60;

struct RuleWeights {
    float arrow_reach = 9;
    float arrow_push = 6;
    float arrow_closing = 8;
    float arrow_side = 0.7f;
    float enemy_reach = 7;
    float enemy_push = 1.5f;
    float kamikaze_push = 4;
    float crowd_reach = 14;
    float crowd_push = 0.6f;
    float momentum = 0.35f;
    float urgency = 3;
    float calm = 0.05f;
    float shot_range = 16;
    float aim_lead = 1;
    friend bool operator==(const RuleWeights &, const RuleWeights &) = default;
};

struct RuleWeightField {
    std::string_view name;
    float RuleWeights::*member;
};

inline constexpr std::array rule_weight_fields{
    RuleWeightField{"arrow_reach", &RuleWeights::arrow_reach},
    RuleWeightField{"arrow_push", &RuleWeights::arrow_push},
    RuleWeightField{"arrow_closing", &RuleWeights::arrow_closing},
    RuleWeightField{"arrow_side", &RuleWeights::arrow_side},
    RuleWeightField{"enemy_reach", &RuleWeights::enemy_reach},
    RuleWeightField{"enemy_push", &RuleWeights::enemy_push},
    RuleWeightField{"kamikaze_push", &RuleWeights::kamikaze_push},
    RuleWeightField{"crowd_reach", &RuleWeights::crowd_reach},
    RuleWeightField{"crowd_push", &RuleWeights::crowd_push},
    RuleWeightField{"momentum", &RuleWeights::momentum},
    RuleWeightField{"urgency", &RuleWeights::urgency},
    RuleWeightField{"calm", &RuleWeights::calm},
    RuleWeightField{"shot_range", &RuleWeights::shot_range},
    RuleWeightField{"aim_lead", &RuleWeights::aim_lead},
};

RuleWeights read_rule_weights(std::string_view json);
std::string rule_weights_text(const RuleWeights &weights);
RuleWeights committed_rule_weights(Difficulty difficulty);

enum class AgentPolicy { idle, flee, rules };
AgentPolicy parse_agent_policy(std::string_view word);
std::string_view agent_policy_word(AgentPolicy policy);

struct AgentTurn {
    kinetra::Vec2 go{};
    std::optional<kinetra::Vec2> shoot;
    friend bool operator==(const AgentTurn &, const AgentTurn &) = default;
};

AgentTurn flee_turn(const kinetra::ControlValue &seen);
AgentTurn rule_turn(const kinetra::ControlValue &seen, const RuleWeights &weights, kinetra::Vec2 previous);
std::vector<std::string> turn_lines(const AgentTurn &turn, const std::optional<AgentTurn> &held);
std::string decimal_text(float value);

kinetra::EpisodeFactory dotio_episodes(Difficulty difficulty, AgentPolicy policy);
kinetra::EpisodePolicyFactory agent_policy(AgentPolicy policy, const RuleWeights &weights = {});
kinetra::EpisodeSettings agent_settings(std::span<const std::uint64_t> seeds, double cap_seconds,
                                        unsigned jobs, std::uint64_t decision_ticks = agent_decision_ticks);

struct AgentScore {
    std::uint64_t seed{};
    double seconds{};
    int kills{};
    std::string reason;
    bool counts{};
    bool capped{};
    std::uint64_t ticks{};
    std::uint64_t fingerprint{};
    friend bool operator==(const AgentScore &, const AgentScore &) = default;
};

AgentScore agent_score(const kinetra::EpisodeResult &result);
kinetra::ControlValue score_value(const AgentScore &score, AgentPolicy policy, Difficulty difficulty);
kinetra::ControlValue score_summary(std::span<const AgentScore> scores, AgentPolicy policy,
                                    Difficulty difficulty, double cap_seconds);
std::string watchable_replay(const kinetra::EpisodeResult &result, Difficulty difficulty);

}
