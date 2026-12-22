#include "reversi/presentation/game_files.h"

#include "reversi/opponents.h"
#include "reversi/replay.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace reversi {
namespace {
using kinetra_lab::Document;

constexpr std::string_view game_file_end = ".json";
constexpr std::uint64_t most_take_backs = 1'000'000;

std::uint32_t seed_from(const nlohmann::json &number) {
    if (!number.is_number_unsigned() ||
        number.get<std::uint64_t>() > std::numeric_limits<std::uint32_t>::max())
        throw std::invalid_argument("A saved Reversi game needs a seed of 32 bits");
    return number.get<std::uint32_t>();
}

int taken_back_from(const nlohmann::json &number) {
    if (!number.is_number_unsigned() || number.get<std::uint64_t>() > most_take_backs)
        throw std::invalid_argument("A saved Reversi game needs a count of moves taken back, from 0");
    return number.get<int>();
}

std::string date_from(const nlohmann::json &data) {
    const auto text = data.at("date").get<std::string>();
    constexpr std::string_view shape = "0000-00-00";
    const bool dated = std::ranges::equal(text, shape, [](char letter, char place) {
        return place == '-' ? letter == '-' : letter >= '0' && letter <= '9';
    });
    if (!dated)
        throw std::invalid_argument("A saved Reversi game needs a date such as 2026-12-22");
    return text;
}

bool newer_first(const SavedGame &a, const SavedGame &b) {
    return kinetra_lab::older_entry(b.entry, a.entry);
}

kinetra_lab::Budget games_budget() {
    auto budget = kinetra_lab::budgets::reversi_games();
    budget.counted = [](const kinetra_lab::StoreEntry &entry) {
        return entry.name.ends_with(game_file_end) && entry.size <= longest_game_file;
    };
    return budget;
}

std::optional<SavedGame> load_game(kinetra_lab::Store &store, const std::string &entry) {
    const auto result = game_format().read(store, entry, nullptr);
    if (result.status != Document::Read::read && result.status != Document::Read::migrated)
        return std::nullopt;
    try {
        return game_from(entry, result.data);
    } catch (const std::exception &) {
        (void)Document::set_aside(store, entry);
        return std::nullopt;
    }
}
}

const Document &game_format() {
    static const Document format("reversi.game", {[](nlohmann::json data) {
                                     data["taken_back"] = 0U;
                                     return data;
                                 }});
    return format;
}

SavedGame saved_game(const Match &match, std::chrono::system_clock::time_point time) {
    return {.entry = kinetra_lab::budgets::reversi_games().prefix + kinetra_lab::time_stamp(time) + "-" +
                     std::to_string(match.settings().seed) + std::string(game_file_end),
            .date = kinetra_lab::iso_date(time),
            .match = match};
}

nlohmann::json game_data(const SavedGame &game) {
    const MatchSettings &settings = game.match.settings();
    return {{"seed", settings.seed},
            {"opponent", std::string(card_of(settings.opponent).key)},
            {"color", std::string(side_key(settings.human))},
            {"moves", moves_text(game.match.moves())},
            {"given_up", game.match.given_up()},
            {"taken_back", game.match.take_backs()},
            {"date", game.date}};
}

SavedGame game_from(std::string entry, const nlohmann::json &data) {
    const MatchSettings settings{.seed = seed_from(data.at("seed")),
                                 .opponent = opponent_named(data.at("opponent").get<std::string>()),
                                 .human = side_named(data.at("color").get<std::string>())};
    return {.entry = std::move(entry),
            .date = date_from(data),
            .match = replayed(settings, moves_from(data.at("moves").get<std::string>()),
                              data.at("given_up").get<bool>(), taken_back_from(data.at("taken_back")))};
}

bool keep_game(kinetra_lab::Store &store, const SavedGame &game) {
    try {
        if (!game_format().write(store, game.entry, game_data(game)))
            return false;
    } catch (const std::exception &) {
        return false;
    }
    try {
        kinetra_lab::trim(store, games_budget(), game.entry);
    } catch (const std::exception &) {
        return true;
    }
    return true;
}

std::vector<SavedGame> load_games(kinetra_lab::Store &store) {
    const auto budget = games_budget();
    std::vector<std::string> entries;
    try {
        for (const auto &entry : store.entries())
            if (entry.name.starts_with(budget.prefix) && budget.counted(entry))
                entries.push_back(entry.name);
    } catch (const std::exception &) {
        return {};
    }
    std::vector<SavedGame> games;
    for (const auto &entry : entries)
        try {
            if (auto game = load_game(store, entry))
                games.push_back(*std::move(game));
        } catch (const std::exception &) {
            continue;
        }
    std::ranges::sort(games, newer_first);
    if (games.size() > budget.keep)
        games.erase(games.begin() + static_cast<std::ptrdiff_t>(budget.keep), games.end());
    return games;
}

void History::load(kinetra_lab::Store &store) {
    games_ = load_games(store);
    games_.insert(games_.end(), unsaved_.begin(), unsaved_.end());
    std::ranges::sort(games_, newer_first);
}

bool History::keep(kinetra_lab::Store &store, SavedGame game) {
    unsaved_.push_back(std::move(game));
    std::erase_if(unsaved_, [&store](const SavedGame &waiting) { return keep_game(store, waiting); });
    return unsaved_.empty();
}
}
