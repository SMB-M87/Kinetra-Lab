#pragma once

#include "kinetra_lab/storage.h"
#include "reversi/ladder.h"

#include <nlohmann/json.hpp>

#include <optional>
#include <span>
#include <string_view>

namespace reversi {
inline constexpr std::string_view ladder_entry = "reversi/ladder.json";
inline constexpr std::string_view settings_entry = "reversi/settings.json";

const kinetra_lab::Document &ladder_format();
const kinetra_lab::Document &settings_format();

nlohmann::json ladder_data(const Ladder &ladder);
Ladder ladder_from(const nlohmann::json &data);

struct LoadedLadder {
    Ladder ladder;
    kinetra_lab::Document::Read status{kinetra_lab::Document::Read::fresh};
};
LoadedLadder load_ladder(kinetra_lab::Store &store);
struct OpponentResult {
    Opponent opponent{};
    Result result{};
};
std::optional<Ladder> keep_results(kinetra_lab::Store &store, std::span<const OpponentResult> results);
std::optional<Ladder> keep_result(kinetra_lab::Store &store, Opponent opponent, Result result);

Side saved_color(kinetra_lab::Store &store);
bool save_color(kinetra_lab::Store &store, Side color);
}
