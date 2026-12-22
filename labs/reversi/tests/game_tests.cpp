#include "reversi/game.h"
#include "reversi/testing/positions.h"

#include <kinetra/simulation/game_search.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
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

Position colours_swapped(const Position &position) {
    return {.discs = {position.of(Side::white), position.of(Side::black)},
            .to_move = opponent(position.to_move)};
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

TEST_CASE("a move is played exactly when it is offered, for every number a square can hold") {
    std::mt19937 random(1314);
    int passes = 0;
    for (int round = 0; round < 12; ++round) {
        CAPTURE(round);
        Position position;
        for (bool over = false; !over;) {
            const std::vector<Move> offered = moves_of(position);
            for (int number = 0; number < 256; ++number) {
                const Move move{static_cast<Square>(number)};
                const bool expected = std::ranges::find(offered, move) != offered.end();
                CAPTURE(number);
                REQUIRE(legal(position, move) == expected);
                if (!expected)
                    REQUIRE_THROWS_AS(play(position, move), std::invalid_argument);
            }
            over = offered.empty();
            REQUIRE(finished(position) == over);
            if (!over) {
                const Move chosen = offered[random() % offered.size()];
                passes += chosen.is_pass() ? 1 : 0;
                position = play(position, chosen);
            }
        }
    }
    CHECK(passes > 0);
}

TEST_CASE("the hash of a position does not depend on the game object") {
    const Position later = play(Position{}, Move{sq("d3")});
    CHECK(Game{}.hash(Position{}) == Game{}.hash(Position{}));
    CHECK(Game{}.hash(later) == Game{}.hash(later));
}

TEST_CASE("the engine's search passes first when the side to move is stuck") {
    const Position white_stuck{.discs = {squares({"a1"}), squares({"b1"})}, .to_move = Side::white};
    const std::vector<Move> line{pass_move, Move{sq("c1")}};
    const auto black_wins = kinetra::alpha_beta_search(Game{}, white_stuck);
    CHECK(black_wins.solved);
    CHECK(black_wins.value == 3 * final_disc_value);
    CHECK(black_wins.principal_variation == line);
    const auto white_wins = kinetra::alpha_beta_search(Game{}, colours_swapped(white_stuck));
    CHECK(white_wins.solved);
    CHECK(white_wins.value == -3 * final_disc_value);
    CHECK(white_wins.principal_variation == line);
}

TEST_CASE("a draw with empty squares left is a final value of zero") {
    const Position draw{.discs = {squares({"a1"}), squares({"h8"})}, .to_move = Side::white};
    CHECK(outcome(draw) == Outcome::draw);
    REQUIRE(Game{}.terminal_value(draw).has_value());
    CHECK(Game{}.terminal_value(draw) == kinetra::GameValue{0});
    const auto result = kinetra::alpha_beta_search(Game{}, draw);
    CHECK(result.solved);
    CHECK(result.value == 0);
    CHECK(result.principal_variation.empty());
}

TEST_CASE("swapping the colours negates the searched value, before and at the end of the game") {
    const Game game;
    std::mt19937 random(1300);
    for (int round = 0; round < 12; ++round) {
        CAPTURE(round);
        Position position;
        const int empties = round % 2 == 0 ? 7 : 30;
        while (disc_count(position.empty()) > empties && !finished(position)) {
            const std::vector<Move> moves = moves_of(position);
            position = play(position, moves[random() % moves.size()]);
        }
        const kinetra::AlphaBetaSettings settings{
            .max_depth = empties == 7 ? std::size_t{20} : std::size_t{4}, .node_budget = 1000000};
        const auto result = kinetra::alpha_beta_search(game, position, settings);
        const auto swapped = kinetra::alpha_beta_search(game, colours_swapped(position), settings);
        CHECK(result.solved == swapped.solved);
        CHECK(result.depth == swapped.depth);
        CHECK(result.value == -swapped.value);
    }
}
