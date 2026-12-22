#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <random>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace reversi;
using namespace reversi::testing;

namespace {
Position quarter_turn(const Position &position) {
    Position result{.discs = {0, 0}, .to_move = position.to_move};
    for (int row = 0; row < board_side; ++row)
        for (int column = 0; column < board_side; ++column)
            for (const Side side : {Side::black, Side::white})
                if ((position.of(side) & square_bit(square_at(column, row))) != 0)
                    result.of(side) |= square_bit(square_at(board_side - 1 - row, column));
    return result;
}

Bitboard slow_flips(const Position &position, Side side, Square square) {
    const auto held = [&](Side by, int column, int row) {
        return column >= 0 && column < board_side && row >= 0 && row < board_side &&
               (position.of(by) & square_bit(square_at(column, row))) != 0;
    };
    const int column = square % board_side;
    const int row = square / board_side;
    if (held(Side::black, column, row) || held(Side::white, column, row))
        return 0;
    Bitboard flipped = 0;
    for (int right = -1; right <= 1; ++right)
        for (int down = -1; down <= 1; ++down) {
            Bitboard line = 0;
            int length = 1;
            for (; held(opponent(side), column + length * right, row + length * down); ++length)
                line |= square_bit(square_at(column + length * right, row + length * down));
            if (held(side, column + length * right, row + length * down))
                flipped |= line;
        }
    return flipped;
}

Position ended_by_two_passes() {
    return diagram(
        {"WWWWWWWW", "WWWWWWWW", "WWWWWWWW", "WWWWWWWW", "WWWWWWW.", "WWWWWW..", "WWWWWW.B", "WWWWWWW."},
        Side::black);
}
}

TEST_CASE("the start holds two discs each in the centre and black moves first") {
    const Position start;
    CHECK(start == diagram({"........", "........", "........", "...WB...", "...BW...", "........",
                            "........", "........"},
                           Side::black));
    CHECK(start.of(Side::black) == squares({"e4", "d5"}));
    CHECK(start.of(Side::white) == squares({"d4", "e5"}));
    CHECK(disc_difference(start) == 0);
    CHECK_FALSE(finished(start));
    CHECK_FALSE(outcome(start));
}

TEST_CASE("each side has its four placements at the start") {
    const Position start;
    CHECK(placements(start, Side::black) == squares({"d3", "c4", "f5", "e6"}));
    CHECK(placements(start, Side::white) == squares({"e3", "f4", "c5", "d6"}));
    CHECK(legal(start, Move{sq("d3")}));
    CHECK_FALSE(legal(start, Move{sq("e3")}));
}

TEST_CASE("a placement flips the enclosed disc and hands over the turn") {
    const Position next = play(Position{}, Move{sq("d3")});
    CHECK(next.of(Side::black) == squares({"d3", "d4", "d5", "e4"}));
    CHECK(next.of(Side::white) == squares({"e5"}));
    CHECK(next.to_move == Side::white);
    CHECK(disc_difference(next) == 3);
}

TEST_CASE("a taken square, a lone square and a square off the board are no placements") {
    const Position start;
    CHECK_FALSE(legal(start, Move{sq("d4")}));
    CHECK_FALSE(legal(start, Move{sq("e4")}));
    CHECK_FALSE(legal(start, Move{sq("a1")}));
    CHECK_FALSE(legal(start, Move{Square{65}}));
    CHECK_FALSE(legal(start, Move{Square{255}}));
    CHECK_THROWS_AS(play(start, Move{sq("d4")}), std::invalid_argument);
    CHECK_THROWS_AS(play(start, Move{sq("a1")}), std::invalid_argument);
    CHECK_THROWS_AS(play(start, Move{Square{65}}), std::invalid_argument);
}

TEST_CASE("one placement flips in all eight directions up to both edges") {
    const Position before = diagram(
        {"B..B..B.", ".W.W.W..", "..WWW...", "BWW.WWWB", "..WWW...", ".W.W.W..", "B..W..W.", "...B...B"},
        Side::black);
    const Position after = play(before, Move{sq("d4")});
    CHECK(after == diagram({"B..B..B.", ".B.B.B..", "..BBB...", "BBBBBBBB", "..BBB...", ".B.B.B..",
                            "B..B..B.", "...B...B"},
                           Side::white));
}

TEST_CASE("a line without an own disc at its end does not flip") {
    const Position row = diagram(
        {"........", "........", "........", ".WWWWWWW", "........", "........", "........", "........"},
        Side::black);
    CHECK(flips(row, Side::black, sq("a4")) == 0);
    const Position gap = diagram(
        {"........", "........", "........", ".WW.WB..", "........", "........", "........", "........"},
        Side::black);
    CHECK(flips(gap, Side::black, sq("a4")) == 0);
    CHECK(flips(gap, Side::black, sq("d4")) == squares({"e4"}));
}

TEST_CASE("a line stops at a side edge instead of wrapping to the next row") {
    const Position right = diagram(
        {"........", "........", "......BW", "WB......", "........", "........", "........", "........"},
        Side::black);
    CHECK(flips(right, Side::black, sq("c4")) == 0);
    CHECK(flips(right, Side::black, sq("f3")) == 0);
    CHECK(placements(right, Side::black) == 0);
    const Position left = diagram(
        {"........", "........", ".....WWW", "B.......", "........", "........", "........", "........"},
        Side::black);
    CHECK(flips(left, Side::black, sq("e3")) == 0);
    CHECK(placements(left, Side::black) == 0);
}

TEST_CASE("a corner flips the full row, column and diagonal that end at it") {
    const std::array<std::string_view, board_side> rows{"BWWWWWW.", "......WW", ".....W.W", "....W..W",
                                                        "...W...W", "..W....W", ".W.....W", "B......B"};
    Position position = diagram(rows, Side::black);
    const std::array<Square, 4> corners{sq("h1"), sq("h8"), sq("a8"), sq("a1")};
    for (const Square corner : corners) {
        CAPTURE(int{corner});
        CHECK(placements(position, Side::black) == square_bit(corner));
        const Position after = play(position, Move{corner});
        CHECK(disc_count(after.of(Side::black)) == 22);
        CHECK(after.of(Side::white) == 0);
        position = quarter_turn(position);
    }
}

TEST_CASE("a side that can place a disc may not pass") {
    CHECK_FALSE(legal(Position{}, pass_move));
    CHECK_THROWS_AS(play(Position{}, pass_move), std::invalid_argument);
}

TEST_CASE("a side that can place no disc passes and the discs stay") {
    const Position stuck = diagram(
        {"BW......", "........", "........", "........", "........", "........", "........", "........"},
        Side::white);
    REQUIRE(placements(stuck, Side::white) == 0);
    CHECK_FALSE(finished(stuck));
    CHECK_FALSE(outcome(stuck));
    CHECK(legal(stuck, pass_move));
    const Position next = play(stuck, pass_move);
    CHECK(next.discs == stuck.discs);
    CHECK(next.to_move == Side::black);
    CHECK(placements(next, Side::black) == squares({"c1"}));
    CHECK_FALSE(legal(next, pass_move));
}

TEST_CASE("the game ends with empty squares left when neither side can move") {
    const Position end = ended_by_two_passes();
    CHECK(placements(end, Side::black) == 0);
    CHECK(placements(end, Side::white) == 0);
    CHECK(finished(end));
    CHECK_FALSE(legal(end, pass_move));
    CHECK_THROWS_AS(play(end, pass_move), std::invalid_argument);
    CHECK(outcome(end) == Outcome::white_wins);
}

TEST_CASE("the side with more discs wins and equal counts draw") {
    const std::string_view black = "BBBBBBBB";
    const std::string_view white = "WWWWWWWW";
    const Position draw = diagram({black, black, black, black, white, white, white, white}, Side::black);
    CHECK(finished(draw));
    CHECK(disc_difference(draw) == 0);
    CHECK(outcome(draw) == Outcome::draw);
    const Position one_more =
        diagram({black, black, black, black, "BWWWWWWW", white, white, white}, Side::white);
    CHECK(disc_difference(one_more) == 2);
    CHECK(outcome(one_more) == Outcome::black_wins);
    const Position one_less =
        diagram({black, black, black, "BBBBBBBW", white, white, white, white}, Side::black);
    CHECK(disc_difference(one_less) == -2);
    CHECK(outcome(one_less) == Outcome::white_wins);
}

TEST_CASE("the shortest win leaves the loser without discs after nine placements") {
    Position position;
    for (const std::string_view name : {"e6", "f4", "e3", "f6", "g5", "d6", "e7", "f5", "c5"}) {
        CAPTURE(name);
        CHECK_FALSE(finished(position));
        position = play(position, Move{sq(name)});
    }
    CHECK(finished(position));
    CHECK(position.of(Side::white) == 0);
    CHECK(disc_difference(position) == 13);
    CHECK(outcome(position) == Outcome::black_wins);
}

TEST_CASE("random games agree with a square by square walk and keep every disc") {
    const Game game;
    std::mt19937 random(1301);
    int passes = 0;
    int full_boards = 0;
    for (int round = 0; round < 200; ++round) {
        Position position;
        std::vector<Move> moves;
        while (!finished(position)) {
            Bitboard expected = 0;
            for (int index = 0; index < square_count; ++index) {
                const Square square = static_cast<Square>(index);
                const Bitboard flipped = slow_flips(position, position.to_move, square);
                REQUIRE(flips(position, position.to_move, square) == flipped);
                if (flipped != 0)
                    expected |= square_bit(square);
            }
            REQUIRE(placements(position, position.to_move) == expected);
            moves.clear();
            game.moves(position, moves);
            REQUIRE_FALSE(moves.empty());
            const std::size_t pick = random() % moves.size();
            const Position next = play(position, moves[pick]);
            REQUIRE((next.of(Side::black) & next.of(Side::white)) == 0);
            const int placed = moves[pick].is_pass() ? 0 : 1;
            REQUIRE(disc_count(next.empty()) == disc_count(position.empty()) - placed);
            passes += 1 - placed;
            position = next;
        }
        full_boards += position.empty() == 0 ? 1 : 0;
    }
    CHECK(passes > 0);
    CHECK(full_boards > 0);
    CHECK(full_boards < 200);
}

TEST_CASE("on every line of the board a placement flips the enclosed discs and an open line flips none") {
    const auto on_board = [](int column, int row) {
        return column >= 0 && column < board_side && row >= 0 && row < board_side;
    };
    int enclosed = 0;
    int open = 0;
    for (int index = 0; index < square_count; ++index)
        for (int right = -1; right <= 1; ++right)
            for (int down = -1; down <= 1; ++down) {
                if (right == 0 && down == 0)
                    continue;
                const Square square = static_cast<Square>(index);
                int column = index % board_side + right;
                int row = index / board_side + down;
                Position position{.discs = {0, 0}, .to_move = Side::black};
                while (on_board(column, row)) {
                    const Bitboard line = position.of(Side::white);
                    const Bitboard end = square_bit(square_at(column, row));
                    CAPTURE(index);
                    CAPTURE(right);
                    CAPTURE(down);
                    CAPTURE(disc_count(line));
                    REQUIRE(flips(position, Side::black, square) == 0);
                    REQUIRE(placements(position, Side::black) == 0);
                    ++open;
                    if (line != 0) {
                        position.of(Side::black) = end;
                        REQUIRE(flips(position, Side::black, square) == line);
                        REQUIRE(placements(position, Side::black) == square_bit(square));
                        position.of(Side::black) = 0;
                        ++enclosed;
                    }
                    position.of(Side::white) |= end;
                    column += right;
                    row += down;
                }
                REQUIRE(flips(position, Side::black, square) == 0);
                REQUIRE(placements(position, Side::black) == 0);
            }
    CHECK(open == 1456);
    CHECK(enclosed == 1036);
}

TEST_CASE("a disc is stable from a corner on, along a full line, and not on an open edge") {
    const Position edges = diagram(
        {"BBB.WW..", "BB......", "B.......", "........", "........", "........", "........", "......WW"},
        Side::black);
    CHECK(stable_discs(edges, Side::black) == squares({"a1", "b1", "c1", "a2", "b2", "a3"}));
    CHECK(stable_discs(edges, Side::white) == squares({"g8", "h8"}));

    const Position full_edge = diagram(
        {"BWWBWBBW", "...W....", "........", "........", "........", "........", "........", "........"},
        Side::black);
    CHECK(stable_discs(full_edge, Side::black) == squares({"a1", "d1", "f1", "g1"}));
    CHECK(stable_discs(full_edge, Side::white) == squares({"b1", "c1", "e1", "h1"}));
    CHECK(stable_discs(Position{}, Side::black) == 0);
}

TEST_CASE("a stable disc keeps its colour to the end of the game") {
    std::mt19937 random(1302);
    int seen = 0;
    for (int round = 0; round < 60; ++round) {
        Position position;
        std::array<Bitboard, 2> stable{};
        while (!finished(position)) {
            for (const Side side : {Side::black, Side::white}) {
                Bitboard &kept = stable[static_cast<std::size_t>(side)];
                REQUIRE((kept & ~stable_discs(position, side)) == 0);
                kept = stable_discs(position, side);
            }
            const std::vector<Move> moves = moves_of(position);
            position = play(position, moves[random() % moves.size()]);
        }
        for (const Side side : {Side::black, Side::white}) {
            const Bitboard kept = stable[static_cast<std::size_t>(side)];
            REQUIRE((kept & ~position.of(side)) == 0);
            seen += disc_count(kept);
        }
        if (position.empty() == 0)
            for (const Side side : {Side::black, Side::white})
                REQUIRE(stable_discs(position, side) == position.of(side));
    }
    CHECK(seen > 0);
}

TEST_CASE("a stable disc keeps its colour whatever both sides still play") {
    int positions = 0;
    int stable = 0;
    const auto explore = [&positions, &stable](const auto &self, const Position &position,
                                               const std::array<Bitboard, 2> &kept) -> void {
        ++positions;
        std::array<Bitboard, 2> now{};
        for (const Side side : {Side::black, Side::white}) {
            const auto index = static_cast<std::size_t>(side);
            REQUIRE((kept[index] & ~position.of(side)) == 0);
            now[index] = kept[index] | stable_discs(position, side);
            stable += disc_count(now[index]);
        }
        for (const Move move : moves_of(position))
            self(self, play(position, move), now);
    };
    for (unsigned seed = 0; seed < 25; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        Position position;
        while (disc_count(position.empty()) > 6 && !finished(position)) {
            const std::vector<Move> moves = moves_of(position);
            position = play(position, moves[random() % moves.size()]);
        }
        explore(explore, position, {});
    }
    CHECK(positions > 1000);
    CHECK(stable > 0);
}
