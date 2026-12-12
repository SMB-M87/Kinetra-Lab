#pragma once

#include "dotio/difficulty.h"

#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <vector>

/// Dotio's balance as a scene file a person edits: the format `dotio.balance`, in the envelope of
/// kinetra_lab/scene_file.h. The values stay logic (dotio::Balance); this is only their JSON.
namespace dotio {

/// The lab name of Dotio's scene entries: a person's balances are `dotio/scenes/<slug>.json`.
inline constexpr std::string_view scene_lab = "dotio";
/// The balance file's format.
inline constexpr std::string_view balance_format = "dotio.balance";
/// The balance file's current version: one more than balance_migrations()' count.
inline constexpr int balance_version = 1;
/// The migrations of older balance files, none yet.
[[nodiscard]] const std::vector<kinetra_lab::Document::Migration> &balance_migrations();

/// The `data` of a balance file, version 1:
/// - `base`: `easy`, `medium` or `hard`, the difficulty the round belongs to; its preset gives
///   every setting the file leaves out.
/// - `settings`: `activeSpawnLimit`, `spawnRateMultiplier`, `crowdLoadMultiplier`,
///   `spawnSpacing`, `movementMultiplier`, `fireIntervalMultiplier`, `projectileSpeed`,
///   `prediction`, `pursuitCycles` and `enemyHits`: every DifficultySettings value but its name.
/// - `tuning`: `wander` (`steering` or `path`), `forces` (`wander`, `attack`, `pursue`, `recover`,
///   `kamikaze`, as a bench variant's) and `strength`; an absent one takes EnemyTuning's default.
///   The path switches (EnemyTuning::paths) are a bench switch and stay out.
/// Every key is written, so a file shows all a person can change.
[[nodiscard]] nlohmann::json balance_data(const Balance &balance);
/// The text of a balance file of `balance`, named `name` and described by `summary`.
[[nodiscard]] std::string balance_file(const Balance &balance, std::string_view name,
                                       std::string_view summary = {});

/// What read_balance() found in a balance file.
struct DecodedBalance {
    /// The envelope's name and summary.
    std::string name, summary;
    /// The balance the file holds; valid for a world only when `problems` is empty.
    Balance balance;
    /// Every problem: the envelope's, then the data's, each with its JSON pointer. The ranges are
    /// those of dotio::validate(); an unknown name is a problem too.
    std::vector<kinetra_lab::SceneProblem> problems;
    /// Whether the file can start a round.
    [[nodiscard]] bool playable() const { return problems.empty(); }
};

/// Reads a balance file's text. Pure, never throws for what the text holds.
[[nodiscard]] DecodedBalance read_balance(std::string_view text);

/// Adds the problems of a balance file's `data` (in the current version) to `problems`: the check
/// kinetra_lab::user_scenes() takes for Dotio.
void check_balance(const nlohmann::json &data, std::vector<kinetra_lab::SceneProblem> &problems);

} // namespace dotio
