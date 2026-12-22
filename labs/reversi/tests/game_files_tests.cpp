#include "reversi/presentation/game_files.h"
#include "reversi/replay.h"
#include "reversi/testing/positions.h"
#include "reversi/testing/throwing_store.h"

#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/page_storage.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace reversi;
using kinetra_lab::MemoryStore;
using reversi::testing::sq;

namespace {
constexpr std::chrono::sys_days first_day{std::chrono::year{2026} / 12 / 22};

Match whole_game(MatchSettings settings) {
    Match match(settings);
    while (match.turn() != Turn::over)
        match.play(testing::moves_of(match.position()).front());
    return match;
}

SavedGame game_at(int second, std::uint32_t seed = 5) {
    return saved_game(whole_game({.seed = seed, .opponent = Opponent::greedy, .human = Side::white}),
                      first_day + std::chrono::seconds{second});
}

std::string document(const std::string &data, int version = 1) {
    return R"({"format": "reversi.game", "version": )" + std::to_string(version) + R"(, "data": )" + data +
           "}";
}

std::string data_with(const std::string &field, const nlohmann::json &value) {
    auto data = game_data(game_at(0));
    data[field] = value;
    return data.dump();
}
}

TEST_CASE("a saved game comes back with its opponent, its color and its final board") {
    MemoryStore store;
    const SavedGame game = game_at(61);
    CHECK(game.entry == "reversi/games/20261222-000101-5.json");
    REQUIRE(keep_game(store, game));
    const auto games = load_games(store);
    REQUIRE(games.size() == 1);
    CHECK(games[0].entry == game.entry);
    CHECK(games[0].date == "2026-12-22");
    CHECK(games[0].match.settings() == game.match.settings());
    CHECK(games[0].match.moves() == game.match.moves());
    CHECK(games[0].match.position() == game.match.position());
    CHECK(games[0].match.result() == game.match.result());
    CHECK_FALSE(games[0].match.given_up());
}

TEST_CASE("a game that was given up comes back as given up") {
    MemoryStore store;
    Match match({.seed = 9, .opponent = Opponent::solver});
    match.play(Move{sq("d3")});
    match.give_up();
    REQUIRE(keep_game(store, saved_game(match, first_day)));
    const auto games = load_games(store);
    REQUIRE(games.size() == 1);
    CHECK(games[0].match.given_up());
    CHECK(games[0].match.position() == match.position());
}

TEST_CASE("the newest 200 games are kept, the newest first") {
    MemoryStore store;
    const auto kept = static_cast<int>(kinetra_lab::budgets::reversi_games_kept);
    for (int second = 0; second < kept + 5; ++second)
        REQUIRE(keep_game(store, game_at(second)));
    CHECK(store.entries().size() == kinetra_lab::budgets::reversi_games_kept);
    CHECK(kinetra_lab::kept_bytes(store) < kinetra_lab::budgets::reversi_game_bytes);
    const auto games = load_games(store);
    REQUIRE(games.size() == kinetra_lab::budgets::reversi_games_kept);
    CHECK(games.front().entry == game_at(kept + 4).entry);
    CHECK(games.back().entry == game_at(5).entry);
}

TEST_CASE("a broken or foreign file is left out and the other games stay") {
    const std::vector<std::string> broken{"",
                                          "not json",
                                          "[]",
                                          R"({"format": "reversi.ladder", "version": 1, "data": {}})",
                                          document("{}"),
                                          document("[]"),
                                          document("null"),
                                          document(data_with("seed", -1)),
                                          document(data_with("seed", 4294967296)),
                                          document(data_with("opponent", "grandmaster")),
                                          document(data_with("color", 3)),
                                          document(data_with("moves", "a1")),
                                          document(data_with("moves", "d3")),
                                          document(data_with("moves", "zz")),
                                          document(data_with("given_up", true)),
                                          document(data_with("given_up", "no")),
                                          document(data_with("date", "<b>yesterday</b>"))};
    for (const auto &text : broken) {
        CAPTURE(text);
        MemoryStore store;
        REQUIRE(keep_game(store, game_at(1)));
        const std::string entry = "reversi/games/20261222-000000-1.json";
        REQUIRE(store.write(entry, text));
        CHECK(load_games(store).size() == 1);
        CHECK_FALSE(store.read(entry));
        CHECK(store.read(entry + ".unreadable") == text);
        CHECK(load_games(store).size() == 1);
    }
}

TEST_CASE("a game of a newer version, a stranger's file and one that is too long are left alone") {
    MemoryStore store;
    const std::string newer = document(data_with("take_backs", 2), 2);
    const std::string longest(longest_game_file + 1, ' ');
    REQUIRE(store.write("reversi/games/20261222-000000-1.json", newer));
    REQUIRE(store.write("reversi/games/notes.txt", "mine"));
    REQUIRE(store.write("reversi/games/20261222-000000-2.json", longest));
    CHECK(load_games(store).empty());
    CHECK(store.read("reversi/games/20261222-000000-1.json") == newer);
    CHECK(store.read("reversi/games/notes.txt") == "mine");
    CHECK(store.read("reversi/games/20261222-000000-2.json") == longest);
    CHECK(store.entries().size() == 3);
}

TEST_CASE("a game that cannot be saved is listed and saved with the next one that can") {
    testing::ThrowingStore store;
    History history;
    store.fail_write = true;
    CHECK_FALSE(history.keep(store, game_at(1)));
    CHECK(history.waiting());
    history.load(store);
    CHECK(history.games().size() == 1);
    store.fail_write = false;
    store.fail_read = true;
    history.load(store);
    CHECK(history.games().size() == 1);
    store.fail_read = false;
    CHECK(history.keep(store, game_at(2)));
    CHECK_FALSE(history.waiting());
    history.load(store);
    REQUIRE(history.games().size() == 2);
    CHECK(history.games()[0].entry == game_at(2).entry);
    CHECK(load_games(store).size() == 2);
}

TEST_CASE("a page that is loaded again still has its games, and a full page loses none") {
    auto keys = std::make_shared<kinetra_lab::testing::FakePageStorage::Keys>();
    const auto page = [&keys](std::size_t room) {
        return kinetra_lab::WebStore(std::make_unique<kinetra_lab::testing::FakePageStorage>(keys, room));
    };
    {
        auto store = page(1 << 20);
        REQUIRE(keep_game(store, game_at(1)));
    }
    auto store = page(1 << 20);
    CHECK(load_games(store).size() == 1);
    auto full = page(10);
    CHECK_FALSE(keep_game(full, game_at(2)));
    CHECK(load_games(full).size() == 1);
}
