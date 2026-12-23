#pragma once

#include "dotio/difficulty.h"

#include <kinetra/control/episodes.h>
#include <kinetra/control/value.h>
#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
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
    float wall_reach = 3;
    float wall_push = 2;
    float momentum = 0.35f;
    float urgency = 3;
    float calm = 0.05f;
    float shot_range = 16;
    float aim_lead = 1;
    float blind_range = 1;
    float wounded_first = 0.5f;
    float mana_reserve = 20;
    float cover_push = 0.5f;
    float cover_low = 1;
    float recover_pull = 2;
    float path_push = 8;
    float path_margin = 0.1f;
    float path_ticks = 60;
    friend bool operator==(const RuleWeights &, const RuleWeights &) = default;
};

struct RuleWeightField {
    std::string_view name;
    float RuleWeights::*member;
    float most;
};

inline constexpr std::array rule_weight_fields{
    RuleWeightField{"arrow_reach", &RuleWeights::arrow_reach, 36},
    RuleWeightField{"arrow_push", &RuleWeights::arrow_push, 24},
    RuleWeightField{"arrow_closing", &RuleWeights::arrow_closing, 32},
    RuleWeightField{"arrow_side", &RuleWeights::arrow_side, 1},
    RuleWeightField{"enemy_reach", &RuleWeights::enemy_reach, 28},
    RuleWeightField{"enemy_push", &RuleWeights::enemy_push, 6},
    RuleWeightField{"kamikaze_push", &RuleWeights::kamikaze_push, 16},
    RuleWeightField{"crowd_reach", &RuleWeights::crowd_reach, 56},
    RuleWeightField{"crowd_push", &RuleWeights::crowd_push, 2.4f},
    RuleWeightField{"wall_reach", &RuleWeights::wall_reach, 8},
    RuleWeightField{"wall_push", &RuleWeights::wall_push, 8},
    RuleWeightField{"momentum", &RuleWeights::momentum, 1},
    RuleWeightField{"urgency", &RuleWeights::urgency, 12},
    RuleWeightField{"calm", &RuleWeights::calm, 0.2f},
    RuleWeightField{"shot_range", &RuleWeights::shot_range, 64},
    RuleWeightField{"aim_lead", &RuleWeights::aim_lead, 2},
    RuleWeightField{"blind_range", &RuleWeights::blind_range, 64},
    RuleWeightField{"wounded_first", &RuleWeights::wounded_first, 4},
    RuleWeightField{"mana_reserve", &RuleWeights::mana_reserve, 100},
    RuleWeightField{"cover_push", &RuleWeights::cover_push, 4},
    RuleWeightField{"cover_low", &RuleWeights::cover_low, 4},
    RuleWeightField{"recover_pull", &RuleWeights::recover_pull, 16},
    RuleWeightField{"path_push", &RuleWeights::path_push, 32},
    RuleWeightField{"path_margin", &RuleWeights::path_margin, 1},
    RuleWeightField{"path_ticks", &RuleWeights::path_ticks, 120},
};

RuleWeights read_rule_weights(std::string_view json);
std::string rule_weights_text(const RuleWeights &weights);
std::string rule_weights_file(const RuleWeights &weights);
RuleWeights committed_rule_weights(Difficulty difficulty);

enum class AgentPolicy { idle, flee, rules, lookahead };
AgentPolicy parse_agent_policy(std::string_view word);
std::string_view agent_policy_word(AgentPolicy policy);

struct AgentTurn {
    kinetra::Vec2 go{};
    std::optional<kinetra::Vec2> shoot;
    friend bool operator==(const AgentTurn &, const AgentTurn &) = default;
};

AgentTurn flee_turn(const kinetra::ControlValue &seen);
AgentTurn rule_turn(const kinetra::ControlValue &seen, const RuleWeights &weights, kinetra::Vec2 previous);

struct LookAhead {
    std::size_t dice = 1;
    std::uint64_t hold_ticks = agent_decision_ticks;
    std::uint64_t horizon_ticks = 60;
    std::size_t shots = 2;
    double health_worth = 1;
    double mana_worth = 0.3;
    double kill_worth = 0.05;
    double death_cost = 2;
    friend bool operator==(const LookAhead &, const LookAhead &) = default;
};

std::vector<kinetra::Vec2> tried_moves();
std::vector<kinetra::Vec2> tried_shots(const kinetra::ControlValue &seen, std::size_t most);
double branch_worth(const kinetra::ControlValue &before, const kinetra::ControlValue &after,
                    std::uint64_t ticks_survived, const LookAhead &look);
AgentTurn look_ahead_turn(const kinetra::EpisodeChannel &channel, const kinetra::ControlValue &seen,
                          const RuleWeights &weights, const std::optional<AgentTurn> &held,
                          const LookAhead &look, std::span<const std::uint64_t> dice);

std::vector<std::string> turn_lines(const AgentTurn &turn, const std::optional<AgentTurn> &held);
std::string decimal_text(float value);

kinetra::EpisodeFactory dotio_episodes(Difficulty difficulty, AgentPolicy policy);
kinetra::EpisodePolicyFactory agent_policy(AgentPolicy policy, const RuleWeights &weights = {},
                                           const LookAhead &look = {});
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

std::vector<double> rule_weights_point(const RuleWeights &weights);
RuleWeights rule_weights_at(std::span<const double> point);

struct AgentTraining {
    Difficulty difficulty{Difficulty::legendary};
    std::vector<std::uint64_t> seeds{};
    double cap_seconds{300};
    std::size_t generations{40};
    std::size_t population{};
    double step{0.15};
    std::uint32_t search_seed{1189};
    unsigned jobs{1};
    RuleWeights start{};
};

struct TrainingGeneration {
    std::size_t generation{};
    double best_mean{};
    double generation_best{};
    double generation_median{};
    double step{};
    RuleWeights best{};
};

struct TrainedWeights {
    RuleWeights weights{};
    double mean_seconds{};
    double start_mean_seconds{};
    double best_candidate_mean_seconds{};
    std::size_t generations{};
    std::size_t evaluations{};
    std::string stop{};
};

double training_mean_seconds(const AgentTraining &training, const RuleWeights &weights);
TrainedWeights
train_rule_weights(const AgentTraining &training,
                   const std::function<void(const TrainingGeneration &)> &each_generation = {});
kinetra::ControlValue generation_value(const TrainingGeneration &generation, Difficulty difficulty);

inline constexpr std::array<std::uint64_t, 4> agent_check_seeds{1001, 1002, 1003, 1004};
inline constexpr double agent_check_cap_seconds = 60;
inline constexpr double agent_check_lookahead_seconds = 5;

std::vector<std::string> agent_check_lines(unsigned jobs = 1);
std::string_view committed_check_text();
std::vector<std::string> committed_check_lines();

}
