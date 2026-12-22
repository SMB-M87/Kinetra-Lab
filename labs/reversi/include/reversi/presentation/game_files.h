#pragma once

#include "kinetra_lab/storage.h"
#include "reversi/match.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace reversi {
inline constexpr std::size_t longest_game_file = std::size_t{16} * 1024;

const kinetra_lab::Document &game_format();

struct SavedGame {
    std::string entry;
    std::string date;
    Match match;
};

SavedGame saved_game(const Match &match, std::chrono::system_clock::time_point time);

nlohmann::json game_data(const SavedGame &game);
SavedGame game_from(std::string entry, const nlohmann::json &data);

bool keep_game(kinetra_lab::Store &store, const SavedGame &game);
std::vector<SavedGame> load_games(kinetra_lab::Store &store);

class History {
  public:
    const std::vector<SavedGame> &games() const { return games_; }
    bool waiting() const { return !unsaved_.empty(); }

    void load(kinetra_lab::Store &store);
    bool keep(kinetra_lab::Store &store, SavedGame game);

  private:
    std::vector<SavedGame> games_, unsaved_;
};
}
