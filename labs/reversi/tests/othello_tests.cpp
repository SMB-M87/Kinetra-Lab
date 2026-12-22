#include "reversi/testing/positions.h"

#include <doctest/doctest.h>

#include <stdexcept>
#include <string_view>
#include <vector>

using namespace reversi;
using namespace reversi::testing;

namespace {
struct OthelloCase {
    std::string_view name;
    Bitboard black;
    Bitboard white;
    Side to_move;
    std::string_view square;
    Bitboard flipped;
};

std::vector<OthelloCase> othello_cases() {
    const Bitboard start_black = squares({"e4", "d5"});
    const Bitboard start_white = squares({"d4", "e5"});
    const Bitboard top_white = squares({"d2", "d3", "d4", "e5"});
    const Bitboard column_white = squares({"d2", "d3", "d4", "d5", "d6", "d7", "e5"});
    const Bitboard right_white = squares({"d4", "e5", "f5", "g5"});
    const Bitboard row_white = squares({"d4", "b5", "c5", "d5", "e5", "f5", "g5"});
    const Bitboard rising_black = squares({"g2", "f3", "e4", "d5"});
    const Bitboard falling_white = squares({"d4", "e5", "f6", "g7"});
    const Bitboard left_top_white = squares({"b2", "c3", "d4", "e5"});
    const Bitboard left_bottom_black = squares({"e4", "d5", "c6", "b7"});
    return {
        {"start, d3 by black", start_black, start_white, Side::black, "d3", squares({"d4"})},
        {"start, d3 by white", start_black, start_white, Side::white, "d3", 0},
        {"start, c3 by white", start_black, start_white, Side::white, "c3", 0},
        {"start, c3 by black", start_black, start_white, Side::black, "c3", 0},
        {"top edge", start_black, top_white, Side::black, "d1", squares({"d2", "d3", "d4"})},
        {"top edge, wrong side", start_black, top_white, Side::white, "d1", 0},
        {"top edge, column almost filled", squares({"e4", "d8"}), column_white, Side::black, "d1",
         squares({"d2", "d3", "d4", "d5", "d6", "d7"})},
        {"top edge, column without an own disc", squares({"e4"}), column_white | squares({"d8"}), Side::black,
         "d1", 0},
        {"right edge", start_black, right_white, Side::black, "h5", squares({"e5", "f5", "g5"})},
        {"right edge, wrong side", start_black, right_white, Side::white, "h5", 0},
        {"right edge, row almost filled", squares({"e4", "a5"}), row_white, Side::black, "h5",
         squares({"b5", "c5", "d5", "e5", "f5", "g5"})},
        {"right edge, row almost filled, wrong side", squares({"e4", "a5"}), row_white, Side::white, "h5", 0},
        {"right top corner", rising_black, squares({"d4", "e5", "c6"}), Side::white, "h1", rising_black},
        {"right top corner, wrong side", rising_black, squares({"d4", "e5", "c6"}), Side::black, "h1", 0},
        {"right bottom corner", squares({"c3", "e4", "d5"}), falling_white, Side::black, "h8", falling_white},
        {"right bottom corner, wrong side", squares({"c3", "e4", "d5"}), falling_white, Side::white, "h8", 0},
        {"left top corner", squares({"e4", "d5", "f6"}), left_top_white, Side::black, "a1", left_top_white},
        {"left top corner, wrong side", squares({"e4", "d5", "f6"}), left_top_white, Side::white, "a1", 0},
        {"left bottom corner", left_bottom_black, squares({"f3", "d4", "e5"}), Side::white, "a8",
         left_bottom_black},
        {"left bottom corner, wrong side", left_bottom_black, squares({"f3", "d4", "e5"}), Side::black, "a8",
         0},
    };
}
}

TEST_CASE("Othello's move cases are allowed or refused as in GameTest.cs") {
    for (const OthelloCase &item : othello_cases()) {
        CAPTURE(item.name);
        const Position before{.discs = {item.black, item.white}, .to_move = item.to_move};
        const Move move{sq(item.square)};
        CHECK(legal(before, move) == (item.flipped != 0));
        if (item.flipped == 0) {
            CHECK_THROWS_AS(play(before, move), std::invalid_argument);
            continue;
        }
        const Side other = opponent(item.to_move);
        Position expected{.discs = {0, 0}, .to_move = other};
        expected.of(item.to_move) = before.of(item.to_move) | item.flipped | squares({item.square});
        expected.of(other) = before.of(other) & ~item.flipped;
        CHECK(play(before, move) == expected);
    }
}

TEST_CASE("Othello's three disc case ends the game when the last black disc is flipped") {
    const Position before{.discs = {squares({"b1"}), squares({"a1", "b2"})}, .to_move = Side::white};
    REQUIRE(legal(before, Move{sq("c1")}));
    const Position after = play(before, Move{sq("c1")});
    CHECK(after.of(Side::white) == squares({"a1", "b1", "c1", "b2"}));
    CHECK(after.of(Side::black) == 0);
    CHECK(finished(after));
    CHECK(outcome(after) == Outcome::white_wins);
}

TEST_CASE("Othello's finish cases end for either side to move, with empty squares or a full board") {
    const Position with_empties = diagram(
        {"WWWWWWWW", "WWWWWWWW", "WWWWWWWW", "WWWWWWW.", "WWWWWW..", "WWWWWW.B", "WWWWWWW.", "WWWWWWWW"},
        Side::black);
    const Position full = diagram(
        {"WWWWWWWW", "WWWWWWWW", "WWWWWWWW", "WWWWWWWB", "WWWWWWBB", "WWWWWWBB", "WWWWWWWB", "WWWWWWWW"},
        Side::black);
    for (Position position : {with_empties, full})
        for (const Side side : {Side::black, Side::white}) {
            position.to_move = side;
            CAPTURE(disc_count(position.empty()));
            CHECK(finished(position));
            CHECK(outcome(position) == Outcome::white_wins);
            CHECK_THROWS_AS(play(position, pass_move), std::invalid_argument);
        }
}
