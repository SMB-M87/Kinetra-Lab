#include "reversi/game.h"
#include "reversi/testing/positions.h"

#include <kinetra/simulation/game_search.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

using namespace reversi;
using namespace reversi::testing;

static_assert(kinetra::SearchGame<Game>);

namespace {
const Position one_empty =
    diagram({"BBBBBBBB", "BBBBBBBB", "BBBBBBBB", "BBBBBBBB", "WWWWWWWW", "WWWWWWWW", "WWWWWWWW", "BWWWWWW."},
            Side::black);

std::vector<Move> moves_of(const Position &position) {
    std::vector<Move> moves;
    Game{}.moves(position, moves);
    return moves;
}

kinetra::GameValue brute_force(const Game &game, const Position &position) {
    if (const auto end = game.terminal_value(position))
        return *end;
    std::vector<Move> moves;
    game.moves(position, moves);
    std::vector<kinetra::GameValue> values;
    for (const Move move : moves)
        values.push_back(brute_force(game, game.apply(position, move)));
    return game.maximizing(position) ? *std::ranges::max_element(values) : *std::ranges::min_element(values);
}
}

TEST_CASE("perft from the start at depths 1 to 8") {
    const Game game;
    const std::vector<std::uint64_t> counts{4, 12, 56, 244, 1396, 8200, 55092, 390216};
    int depth = 0;
    for (const std::uint64_t count : counts) {
        ++depth;
        CAPTURE(depth);
        CHECK(perft(game, Position{}, depth) == count);
    }
}

TEST_CASE("moves are the placements in square order, a pass only without one, and none at the end") {
    CHECK(moves_of(Position{}) ==
          std::vector<Move>{Move{sq("d3")}, Move{sq("c4")}, Move{sq("f5")}, Move{sq("e6")}});
    const Position stuck = diagram(
        {"BW......", "........", "........", "........", "........", "........", "........", "........"},
        Side::white);
    CHECK(moves_of(stuck) == std::vector<Move>{pass_move});
    const Position end = play(one_empty, Move{sq("h8")});
    CHECK(moves_of(end).empty());
}

TEST_CASE("black is the maximizing side and a finished game outranks every evaluation") {
    const Game game;
    CHECK(game.maximizing(Position{}));
    CHECK_FALSE(game.maximizing(play(Position{}, Move{sq("d3")})));
    CHECK_FALSE(game.terminal_value(Position{}));
    CHECK(game.evaluate(play(Position{}, Move{sq("d3")})) == 3);
    const Position end = play(one_empty, Move{sq("h8")});
    CHECK(game.terminal_value(end) == final_disc_value * disc_difference(end));
    CHECK(final_disc_value > square_count);
}

TEST_CASE("the hash is the same for the same position and tells every position to depth 6 apart") {
    const Game game;
    using Key = std::tuple<Bitboard, Bitboard, Side>;
    std::map<std::uint64_t, Key> positions;
    std::set<Key> seen;
    std::vector<Position> layer{Position{}};
    std::size_t visited = 0;
    for (int depth = 0; depth <= 6; ++depth) {
        std::vector<Position> next;
        for (const Position &position : layer) {
            ++visited;
            const Key key{position.of(Side::black), position.of(Side::white), position.to_move};
            seen.insert(key);
            const auto [entry, added] = positions.try_emplace(game.hash(position), key);
            CHECK(entry->second == key);
            for (const Move move : moves_of(position))
                next.push_back(game.apply(position, move));
        }
        layer = std::move(next);
    }
    CHECK(positions.size() == seen.size());
    CHECK(seen.size() < visited);
}

TEST_CASE("the hash tells the side to move apart") {
    Position other;
    other.to_move = Side::white;
    CHECK(Game{}.hash(other) != Game{}.hash(Position{}));
}

TEST_CASE("the engine's search plays the rules") {
    const Game game;
    const auto result =
        kinetra::alpha_beta_search(game, Position{}, {.max_depth = 5, .node_budget = 1000000});
    REQUIRE(result.principal_variation.size() == 5);
    CHECK(result.depth == 5);
    CHECK_FALSE(result.solved);
    Position position;
    for (const Move move : result.principal_variation) {
        REQUIRE(legal(position, move));
        position = game.apply(position, move);
    }
    CHECK(game.evaluate(position) == result.value);
}

TEST_CASE("the engine's search solves endgames with passes as a brute force does") {
    const Game game;
    int passes = 0;
    for (std::size_t line = 0; line < 12; ++line) {
        CAPTURE(line);
        Position position;
        for (std::size_t ply = 0; disc_count(position.empty()) > 7 && !finished(position); ++ply) {
            const std::vector<Move> moves = moves_of(position);
            position = game.apply(position, moves[(ply * (line + 3) + line) % moves.size()]);
        }
        const auto result =
            kinetra::alpha_beta_search(game, position, {.max_depth = 20, .node_budget = 1000000});
        CHECK(result.solved);
        CHECK(result.value == brute_force(game, position));
        for (const Move move : result.principal_variation) {
            passes += move.is_pass() ? 1 : 0;
            position = game.apply(position, move);
        }
        CHECK(game.terminal_value(position) == result.value);
    }
    CHECK(passes > 0);
}
