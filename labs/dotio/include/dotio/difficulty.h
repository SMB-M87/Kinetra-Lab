#pragma once

#include <kinetra/simulation/path_smoothing.h>

#include <array>
#include <cstddef>
#include <stdexcept>
#include <string_view>

namespace dotio {
enum class Difficulty { easy, medium, hard, legendary };
inline constexpr std::size_t default_difficulty = static_cast<std::size_t>(Difficulty::medium);

struct DifficultySettings {
    std::string_view name;
    int active_spawn_limit;
    float spawn_rate_multiplier, crowd_load_multiplier, spawn_spacing;
    float movement_multiplier, fire_interval_multiplier, projectile_speed, prediction;
    int pursuit_cycles;
    int enemy_hits;
    float kill_gift_chance;
    float first_elite_share, later_elite_share;
    float first_hunter_seconds, later_hunter_seconds;
    friend bool operator==(const DifficultySettings &, const DifficultySettings &) = default;
};
inline constexpr std::array difficulty_presets{DifficultySettings{.name = "EASY",
                                                                  .active_spawn_limit = 8,
                                                                  .spawn_rate_multiplier = 1.f,
                                                                  .crowd_load_multiplier = 1.f,
                                                                  .spawn_spacing = 350,
                                                                  .movement_multiplier = 0.85f,
                                                                  .fire_interval_multiplier = 1.35f,
                                                                  .projectile_speed = 11,
                                                                  .prediction = 0.45f,
                                                                  .pursuit_cycles = 6,
                                                                  .enemy_hits = 1,
                                                                  .kill_gift_chance = 0.3f,
                                                                  .first_elite_share = 0.01f,
                                                                  .later_elite_share = 0.04f,
                                                                  .first_hunter_seconds = 360,
                                                                  .later_hunter_seconds = 300},
                                               DifficultySettings{.name = "MEDIUM",
                                                                  .active_spawn_limit = 12,
                                                                  .spawn_rate_multiplier = 1.5f,
                                                                  .crowd_load_multiplier = 0.7f,
                                                                  .spawn_spacing = 325,
                                                                  .movement_multiplier = 1.f,
                                                                  .fire_interval_multiplier = 1.f,
                                                                  .projectile_speed = 13,
                                                                  .prediction = 0.8f,
                                                                  .pursuit_cycles = 10,
                                                                  .enemy_hits = 2,
                                                                  .kill_gift_chance = 0.25f,
                                                                  .first_elite_share = 0.02f,
                                                                  .later_elite_share = 0.08f,
                                                                  .first_hunter_seconds = 360,
                                                                  .later_hunter_seconds = 300},
                                               DifficultySettings{.name = "HARD",
                                                                  .active_spawn_limit = 18,
                                                                  .spawn_rate_multiplier = 2.f,
                                                                  .crowd_load_multiplier = 0.5f,
                                                                  .spawn_spacing = 275,
                                                                  .movement_multiplier = 1.1f,
                                                                  .fire_interval_multiplier = 0.8f,
                                                                  .projectile_speed = 15,
                                                                  .prediction = 1.f,
                                                                  .pursuit_cycles = 16,
                                                                  .enemy_hits = 3,
                                                                  .kill_gift_chance = 0.25f,
                                                                  .first_elite_share = 0.03f,
                                                                  .later_elite_share = 0.1f,
                                                                  .first_hunter_seconds = 180,
                                                                  .later_hunter_seconds = 180},
                                               DifficultySettings{.name = "LEGENDARY",
                                                                  .active_spawn_limit = 24,
                                                                  .spawn_rate_multiplier = 2.5f,
                                                                  .crowd_load_multiplier = 0.4f,
                                                                  .spawn_spacing = 250,
                                                                  .movement_multiplier = 1.2f,
                                                                  .fire_interval_multiplier = 0.65f,
                                                                  .projectile_speed = 17,
                                                                  .prediction = 1.f,
                                                                  .pursuit_cycles = 22,
                                                                  .enemy_hits = 4,
                                                                  .kill_gift_chance = 0.25f,
                                                                  .first_elite_share = 0.04f,
                                                                  .later_elite_share = 0.12f,
                                                                  .first_hunter_seconds = 120,
                                                                  .later_hunter_seconds = 180}};
inline constexpr std::size_t difficulty_count = difficulty_presets.size();
static_assert(difficulty_count == static_cast<std::size_t>(Difficulty::legendary) + 1);

inline const DifficultySettings &settings_for(Difficulty difficulty) {
    const auto index = static_cast<std::size_t>(difficulty);
    if (index >= difficulty_presets.size())
        throw std::invalid_argument("Unsupported Dotio difficulty");
    return difficulty_presets[index];
}
inline std::string_view difficulty_word(Difficulty difficulty) {
    constexpr std::array<std::string_view, difficulty_count> words{"easy", "medium", "hard", "legendary"};
    return words.at(static_cast<std::size_t>(difficulty));
}
inline Difficulty parse_difficulty(std::string_view name) {
    if (name == "easy")
        return Difficulty::easy;
    if (name == "medium")
        return Difficulty::medium;
    if (name == "hard")
        return Difficulty::hard;
    if (name == "legendary")
        return Difficulty::legendary;
    throw std::invalid_argument("Difficulty must be easy, medium, hard or legendary");
}

enum class WanderMode {
    steering,
    path,
};

inline constexpr float max_movement_multiplier = 4.f;
inline constexpr float max_state_force = 3.f;

struct PathSettings {
    kinetra::PathSmoothing smoothing{kinetra::PathSmoothing::fillet};
    bool pursuit{true};
    friend bool operator==(const PathSettings &, const PathSettings &) = default;
};
inline constexpr PathSettings cell_by_cell_paths{.smoothing = kinetra::PathSmoothing::none, .pursuit = false};

inline constexpr int max_strength = 4;

struct EnemyTuning {
    WanderMode wander{WanderMode::steering};
    float wander_force{0.75f};
    float attack_force{0.85f};
    float pursue_force{0.85f};
    float recover_force{1.1f};
    float kamikaze_force{1.3f};
    float hunt_force{0.5f};
    PathSettings paths;
    int strength{};
    friend bool operator==(const EnemyTuning &, const EnemyTuning &) = default;
};

void validate(const DifficultySettings &settings);
void validate(const EnemyTuning &tuning);
struct Balance {
    Difficulty difficulty{Difficulty::medium};
    DifficultySettings settings;
    EnemyTuning tuning{};

    explicit Balance(Difficulty preset = Difficulty::medium)
        : difficulty(preset), settings(settings_for(preset)) {}
    void reset() {
        settings = settings_for(difficulty);
        tuning = {};
    }
};
}
