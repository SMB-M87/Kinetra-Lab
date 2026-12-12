#include "dotio/presentation/balance_file.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace dotio {
namespace {
using kinetra_lab::SceneFields;
using kinetra_lab::SceneProblem;

/// The upper limit of a value validate() leaves open: the largest float, so a value read stays one.
constexpr double unbounded = std::numeric_limits<float>::max();
/// The upper limit of a count validate() leaves open.
constexpr int most = std::numeric_limits<int>::max();

constexpr std::array<std::string_view, 3> base_names{"easy", "medium", "hard"};

/// `value` as the double with the shortest decimal that reads back as `value`: 0.85f is written
/// as 0.85, not 0.8500000238418579, and reads back exactly.
double decimal(float value) {
    std::array<char, 32> text{};
    const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{})
        return double(value);
    return std::stod(std::string(text.data(), end));
}

/// Field `name` of `fields` as a float in `[low, high]`, `fallback` when absent or invalid.
float number(SceneFields &fields, std::string_view name, double low, double high, float fallback) {
    return static_cast<float>(fields.number(name, low, high, double(fallback)));
}

/// Reads `data` into a balance, adding every problem to `problems`. The base difficulty's preset
/// and the default tuning fill what the file leaves out or gets wrong.
Balance balance_of(const nlohmann::json &data, std::vector<SceneProblem> &problems) {
    SceneFields fields(&data, "/data", problems);
    const auto base =
        fields.choice("base", {base_names[0], base_names[1], base_names[2]}, std::size_t(Difficulty::medium));
    Balance balance(static_cast<Difficulty>(base));

    auto &values = balance.settings;
    auto settings = fields.object("settings");
    values.active_spawn_limit = settings.integer("activeSpawnLimit", 0, most, values.active_spawn_limit);
    values.spawn_rate_multiplier =
        number(settings, "spawnRateMultiplier", 0, unbounded, values.spawn_rate_multiplier);
    values.crowd_load_multiplier =
        number(settings, "crowdLoadMultiplier", 0, unbounded, values.crowd_load_multiplier);
    values.spawn_spacing = number(settings, "spawnSpacing", 0, unbounded, values.spawn_spacing);
    values.movement_multiplier =
        number(settings, "movementMultiplier", 0, max_movement_multiplier, values.movement_multiplier);
    values.fire_interval_multiplier =
        number(settings, "fireIntervalMultiplier", 0, unbounded, values.fire_interval_multiplier);
    // The only open limit: aiming divides by the speed, so zero is out too.
    const auto speed = settings.field("projectileSpeed");
    const auto preset_speed = values.projectile_speed;
    values.projectile_speed = static_cast<float>(speed.number(0, unbounded, double(preset_speed)));
    if (values.projectile_speed <= 0) {
        speed.problem(speed.raw()->dump() + " is not above 0");
        values.projectile_speed = preset_speed;
    }
    values.prediction = number(settings, "prediction", 0, unbounded, values.prediction);
    values.pursuit_cycles = settings.integer("pursuitCycles", 1, most, values.pursuit_cycles);
    values.enemy_hits = settings.integer("enemyHits", 1, most, values.enemy_hits);
    settings.finish();

    auto &tuning = balance.tuning;
    auto enemies = fields.object("tuning");
    tuning.wander =
        enemies.choice("wander", {"steering", "path"}, 0) == 1 ? WanderMode::path : WanderMode::steering;
    auto forces = enemies.object("forces");
    tuning.wander_force = number(forces, "wander", 0, max_state_force, tuning.wander_force);
    tuning.attack_force = number(forces, "attack", 0, max_state_force, tuning.attack_force);
    tuning.pursue_force = number(forces, "pursue", 0, max_state_force, tuning.pursue_force);
    tuning.recover_force = number(forces, "recover", 0, max_state_force, tuning.recover_force);
    tuning.kamikaze_force = number(forces, "kamikaze", 0, max_state_force, tuning.kamikaze_force);
    forces.finish();
    tuning.strength = enemies.integer("strength", 0, max_strength, tuning.strength);
    enemies.finish();
    fields.finish();

    // The readers above hold validate()'s limits; this keeps the two from drifting apart.
    try {
        validate(balance.settings);
        validate(balance.tuning);
    } catch (const std::invalid_argument &error) {
        problems.push_back({"/data", error.what()});
    }
    return balance;
}
} // namespace

const std::vector<kinetra_lab::Document::Migration> &balance_migrations() {
    static const std::vector<kinetra_lab::Document::Migration> migrations;
    return migrations;
}

nlohmann::json balance_data(const Balance &balance) {
    const auto &values = balance.settings;
    const auto &tuning = balance.tuning;
    return {
        {"base", base_names.at(std::size_t(balance.difficulty))},
        {"settings",
         {{"activeSpawnLimit", values.active_spawn_limit},
          {"spawnRateMultiplier", decimal(values.spawn_rate_multiplier)},
          {"crowdLoadMultiplier", decimal(values.crowd_load_multiplier)},
          {"spawnSpacing", decimal(values.spawn_spacing)},
          {"movementMultiplier", decimal(values.movement_multiplier)},
          {"fireIntervalMultiplier", decimal(values.fire_interval_multiplier)},
          {"projectileSpeed", decimal(values.projectile_speed)},
          {"prediction", decimal(values.prediction)},
          {"pursuitCycles", values.pursuit_cycles},
          {"enemyHits", values.enemy_hits}}},
        {"tuning",
         {{"wander", tuning.wander == WanderMode::path ? "path" : "steering"},
          {"forces",
           {{"wander", decimal(tuning.wander_force)},
            {"attack", decimal(tuning.attack_force)},
            {"pursue", decimal(tuning.pursue_force)},
            {"recover", decimal(tuning.recover_force)},
            {"kamikaze", decimal(tuning.kamikaze_force)}}},
          {"strength", tuning.strength}}},
    };
}

std::string balance_file(const Balance &balance, std::string_view name, std::string_view summary) {
    return kinetra_lab::encode_scene(balance_format, balance_version, name, summary, balance_data(balance));
}

DecodedBalance read_balance(std::string_view text) {
    auto scene = kinetra_lab::decode_scene(text, balance_format, balance_migrations());
    DecodedBalance result;
    result.name = std::move(scene.name);
    result.summary = std::move(scene.summary);
    if (scene.status == kinetra_lab::Document::Read::read ||
        scene.status == kinetra_lab::Document::Read::migrated)
        result.balance = balance_of(scene.data, scene.problems);
    result.problems = std::move(scene.problems);
    return result;
}

void check_balance(const nlohmann::json &data, std::vector<SceneProblem> &problems) {
    (void)balance_of(data, problems);
}

} // namespace dotio
