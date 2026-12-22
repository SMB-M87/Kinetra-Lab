#include "reversi/presentation/effects.h"
#include "reversi/presentation/end_screen.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"
#include "reversi/presentation/sound.h"
#include "reversi/presentation/table.h"
#include "reversi/testing/positions.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace reversi;
using reversi::testing::sq;

namespace {
constexpr double frame_seconds = 1.0 / 60;
const kinetra::ui::Motion full{};
const kinetra::ui::Motion calm = kinetra::ui::calm_motion;

struct Heard {
    Moment moment;
    std::size_t turn{};
    double at{};
};

struct Board {
    kinetra::ui::Motion motion;
    Table table;
    Effects effects{table};
    kinetra::Camera2D camera{};
    Layout layout;
    std::vector<Heard> heard{};
    double since_turn{};

    explicit Board(MatchSettings settings = {.seed = 4}, const kinetra::ui::Motion &shown = full)
        : motion(shown), table(settings) {
        camera.viewport = {1280, 800};
        layout = layout_for(camera.viewport);
    }
    void take() {
        effects.follow(table);
        for (const Moment &moment : effects.moments()) {
            if (moment.kind == MomentKind::place)
                since_turn = 0;
            heard.push_back({moment, table.match().moves().size(), since_turn});
        }
        effects.throw_sparks(table, layout, camera, motion);
    }
    void frame(double seconds = frame_seconds) {
        since_turn += seconds;
        effects.advance(seconds, table, motion);
        table.advance(seconds);
        take();
    }
    void wait(double seconds) {
        for (double waited = 0; waited < seconds; waited += frame_seconds)
            frame();
    }
    bool place(Square square) {
        effects.advance(0, table, motion);
        const bool placed = table.place(square);
        take();
        return placed;
    }
    Square first_choice() const { return static_cast<Square>(std::countr_zero(table.match().choices())); }
    DiscPose disc(Square square) const { return effects.disc(square, table, motion); }
    int count(MomentKind kind) const {
        return static_cast<int>(
            std::ranges::count_if(heard, [kind](const Heard &each) { return each.moment.kind == kind; }));
    }
};

void play_out(Board &board, double seconds = frame_seconds) {
    while (board.table.stage() != Stage::over)
        if (board.table.stage() == Stage::choosing)
            REQUIRE(board.place(board.first_choice()));
        else
            board.frame(seconds);
    board.wait(longest_turn_seconds + end_hold_seconds);
}

void reach_long_turn(Board &board, double seconds) {
    for (int turn = 0; turn < 60; ++turn) {
        REQUIRE(board.table.stage() == Stage::choosing);
        const Bitboard choices = board.table.match().choices();
        for (Square square = 0; square < square_count; ++square) {
            if ((choices & square_bit(square)) == 0)
                continue;
            const Position &position = board.table.match().position();
            const Turned turned{Move{square}, position.to_move, flips(position, position.to_move, square)};
            if (turn_seconds(turned) >= seconds) {
                REQUIRE(board.place(square));
                return;
            }
        }
        REQUIRE(board.place(board.first_choice()));
        while (board.table.stage() == Stage::thinking || board.table.stage() == Stage::passing)
            board.frame();
        board.wait(longest_turn_seconds);
    }
    FAIL("no long turn in this game");
}

std::array<Match, 3> ended_matches(Side human) {
    std::array<std::optional<Match>, 3> found;
    for (std::uint32_t seed = 0; seed < 3000 && !(found[0] && found[1] && found[2]); ++seed) {
        Match match({.seed = seed, .human = human});
        while (match.turn() != Turn::over)
            match.play(match.must_pass() ? pass_move
                       : match.turn() == Turn::human
                           ? Move{static_cast<Square>(std::countr_zero(match.choices()))}
                           : match.opponent_answer().move);
        const int own = disc_count(match.position().of(human));
        const int other = disc_count(match.position().of(opponent(human)));
        found[own > other ? 0 : own < other ? 1 : 2] = match;
    }
    REQUIRE(found[0]);
    REQUIRE(found[1]);
    REQUIRE(found[2]);
    return {*found[0], *found[1], *found[2]};
}
}

TEST_CASE("a turn's discs turn over once each, one step further out at a time") {
    Board board;
    reach_long_turn(board, flip_start(3) + flip_seconds);
    const Turned turned = board.table.newest_turn();
    const auto turn = board.table.match().moves().size();
    board.wait(turn_seconds(turned));
    std::vector<Heard> of_turn;
    std::ranges::copy_if(board.heard, std::back_inserter(of_turn),
                         [turn](const Heard &each) { return each.turn == turn; });
    REQUIRE(of_turn.size() == static_cast<std::size_t>(1 + disc_count(turned.flipped)));
    CHECK(of_turn.front().moment == Moment{MomentKind::place, turned.move.square});
    Bitboard seen = 0;
    int farthest = 0;
    for (std::size_t at = 1; at < of_turn.size(); ++at) {
        const auto &[moment, _, when] = of_turn[at];
        REQUIRE(moment.kind == MomentKind::flip);
        CHECK((turned.flipped & square_bit(moment.square)) != 0);
        CHECK((seen & square_bit(moment.square)) == 0);
        seen |= square_bit(moment.square);
        CHECK(moment.steps == steps_between(turned.move.square, moment.square));
        CHECK(moment.steps >= farthest);
        farthest = moment.steps;
        CHECK(when >= flip_start(moment.steps) - 1e-9);
        CHECK(when < flip_start(moment.steps) + 2 * frame_seconds);
    }
    CHECK(seen == turned.flipped);
    CHECK(farthest >= 3);
}

TEST_CASE("a whole game tells every place, flip, pass and its result once, with full motion and in calm") {
    for (const auto &motion : {full, calm}) {
        bool passed = false;
        for (std::uint32_t seed = 0; seed < 12; ++seed) {
            CAPTURE(seed);
            Board board({.seed = seed}, motion);
            int places = 0, turned = 0, passes = 0;
            while (board.table.stage() != Stage::over) {
                if (board.table.stage() == Stage::choosing) {
                    board.wait(longest_turn_seconds);
                    REQUIRE(board.place(board.first_choice()));
                } else {
                    const auto before = board.table.match().moves().size();
                    while (board.table.match().moves().size() == before)
                        board.frame();
                }
                const Turned &newest = board.table.newest_turn();
                (newest.move.is_pass() ? passes : places) += 1;
                turned += disc_count(newest.flipped);
            }
            board.wait(longest_turn_seconds);
            CHECK(board.count(MomentKind::place) == places);
            CHECK(board.count(MomentKind::flip) == turned);
            CHECK(board.count(MomentKind::pass) == passes);
            CHECK(board.count(MomentKind::won) + board.count(MomentKind::lost) +
                      board.count(MomentKind::drew) ==
                  1);
            const int difference = disc_difference(board.table.match().position());
            CHECK(board.heard.back().moment.kind == (difference > 0   ? MomentKind::won
                                                     : difference < 0 ? MomentKind::lost
                                                                      : MomentKind::drew));
            passed = passed || passes > 0;
        }
        CHECK(passed);
    }
}

TEST_CASE("the moments of a game are the same at any frame rate") {
    Board fine, coarse;
    play_out(fine);
    play_out(coarse, 0.25);
    CHECK(fine.table.match().moves() == coarse.table.match().moves());
    CHECK(fine.count(MomentKind::place) == coarse.count(MomentKind::place));
    CHECK(fine.count(MomentKind::pass) == coarse.count(MomentKind::pass));
    CHECK(fine.heard.back().moment == coarse.heard.back().moment);
}

TEST_CASE("a disc shows its old side until it stands on edge, then its new side") {
    Board board;
    board.wait(start_seconds);
    REQUIRE(board.place(sq("d3")));
    CHECK(board.disc(sq("d3")).side == Side::black);
    double thinnest = 1;
    bool turned = false;
    for (double waited = 0; waited < first_flip_seconds + flip_seconds; waited += 0.005) {
        const DiscPose pose = board.disc(sq("d4"));
        CHECK_FALSE(pose.marked);
        CHECK_FALSE((turned && pose.side == Side::white));
        turned = turned || pose.side == Side::black;
        if (waited <= first_flip_seconds) {
            CHECK(pose.side == Side::white);
            CHECK(pose.open == doctest::Approx(1).epsilon(0.02));
        }
        thinnest = std::min(thinnest, static_cast<double>(pose.open));
        board.frame(0.005);
    }
    CHECK(thinnest < 0.15);
    board.frame();
    CHECK(board.disc(sq("d4")).side == Side::black);
    CHECK(board.disc(sq("d4")).open == 1);
    CHECK(board.disc(sq("d5")).open == 1);
}

TEST_CASE("the newest disc swells and flares once, then glows steadily") {
    Board board;
    REQUIRE(board.place(sq("d3")));
    const float rest = Board{}.effects.glow(full);
    CHECK(rest > 0);
    board.wait(0.05);
    CHECK(board.disc(sq("d3")).swell > 1);
    CHECK(board.disc(sq("d5")).swell == 1);
    CHECK(board.effects.glow(full) > rest);
    CHECK(board.effects.glow(calm) == rest);
    CHECK(board.effects.sparks().size() > 0);
    board.wait(0.4);
    CHECK(board.disc(sq("d3")).swell == 1);
    CHECK(board.effects.glow(full) == rest);
}

TEST_CASE("calm mode turns discs at once, rings them while the turn lasts and moves nothing") {
    Board board({.seed = 4}, calm);
    for (const char *square : {"d4", "e4", "d5", "e5"})
        CHECK_FALSE(board.disc(sq(square)).flight);
    const float ring = board.effects.ring_scale(sq("d3"));
    board.wait(1.3);
    CHECK(board.effects.ring_scale(sq("d3")) == ring);
    REQUIRE(board.place(sq("d3")));
    const double turn = turn_seconds(board.table.newest_turn());
    for (double waited = 0; waited < turn - frame_seconds; waited += frame_seconds) {
        const DiscPose pose = board.disc(sq("d4"));
        CHECK(pose.side == Side::black);
        CHECK(pose.open == 1);
        CHECK(pose.marked);
        CHECK(board.disc(sq("d3")).swell == 1);
        CHECK_FALSE(board.disc(sq("d5")).marked);
        CHECK(board.effects.sparks().empty());
        board.frame();
    }
    board.wait(3 * frame_seconds);
    CHECK_FALSE(board.disc(sq("d4")).marked);
}

TEST_CASE("the first four discs fly to their squares one after another, at every new game") {
    Board board;
    constexpr std::array<const char *, 4> squares{"d4", "e4", "d5", "e5"};
    for (int game = 0; game < 2; ++game) {
        for (const char *square : squares) {
            REQUIRE(board.disc(sq(square)).flight);
            CHECK(*board.disc(sq(square)).flight == 0);
        }
        board.wait(start_seconds / 2);
        float ahead = 1;
        for (const char *square : squares) {
            const float flown = board.disc(sq(square)).flight.value_or(1.f);
            CHECK(flown <= ahead);
            ahead = flown;
        }
        CHECK(ahead < 1);
        board.wait(start_seconds / 2 + 2 * frame_seconds);
        for (const char *square : squares)
            CHECK_FALSE(board.disc(sq(square)).flight);
        CHECK(board.heard.empty());
        REQUIRE(board.place(sq("d3")));
        board.table.new_game();
        board.effects.advance(0, board.table, board.motion);
        board.effects.follow(board.table);
        CHECK(board.effects.sparks().empty());
        board.heard.clear();
    }
}

TEST_CASE("a new game shows what its board shows when it is opened alone, whatever it ends") {
    for (const double played : {0.0, 0.03, 0.1, 0.4}) {
        CAPTURE(played);
        Board used, opened({.seed = 5});
        used.effects.point_at(sq("d3"));
        used.wait(0.3);
        REQUIRE(used.place(sq("d3")));
        used.wait(played);
        used.effects.point_at(std::nullopt);
        used.table.new_game();
        REQUIRE(used.table.match().settings() == opened.table.match().settings());
        used.take();
        const std::size_t told = used.heard.size();
        const auto same = [&] {
            CHECK(used.effects.glow(full) == opened.effects.glow(full));
            CHECK(used.effects.ring_scale(sq("d3")) == opened.effects.ring_scale(sq("d3")));
            CHECK(used.effects.sparks().empty());
            for (const char *start : {"d4", "e4", "d5", "e5"})
                CHECK(used.effects.disc(sq(start), used.table, full).flight ==
                      opened.effects.disc(sq(start), opened.table, full).flight);
        };
        same();
        for (int frame = 0; frame < 60; ++frame) {
            used.frame();
            opened.frame();
            same();
        }
        CHECK(used.heard.size() == told);
    }
}

TEST_CASE("the rings breathe together, and only the one under the pointer grows") {
    Board board;
    float least = 10, most = 0;
    for (int frame = 0; frame < 120; ++frame) {
        board.frame();
        const float scale = board.effects.ring_scale(sq("d3"));
        CHECK(scale == board.effects.ring_scale(sq("c4")));
        least = std::min(least, scale);
        most = std::max(most, scale);
    }
    CHECK(least == doctest::Approx(1).epsilon(0.01));
    CHECK(most > 1.1f);
    CHECK(most < 1.2f);
    for (const auto &motion : {full, calm}) {
        Board pointed({.seed = 4}, motion);
        pointed.effects.point_at(sq("d3"));
        pointed.wait(0.2);
        CHECK(pointed.effects.ring_scale(sq("d3")) > pointed.effects.ring_scale(sq("c4")) + 0.3f);
        pointed.effects.point_at(std::nullopt);
        pointed.wait(0.2);
        CHECK(pointed.effects.ring_scale(sq("d3")) == pointed.effects.ring_scale(sq("c4")));
    }
}

TEST_CASE("a disc placed while the opponent's discs still turn finishes them and starts its own turn") {
    Board board;
    REQUIRE(board.place(sq("d3")));
    while (board.table.stage() != Stage::choosing)
        board.frame();
    const Bitboard turning = board.table.newest_turn().flipped;
    REQUIRE(turning != 0);
    const Square placed = board.first_choice();
    REQUIRE(board.place(placed));
    const Turned &turned = board.table.newest_turn();
    for (Square square = 0; square < square_count; ++square)
        if ((turning & ~turned.flipped & square_bit(square)) != 0) {
            CHECK(board.disc(square).open == 1);
            CHECK(board.disc(square).side == Side::white);
        }
    CHECK(board.heard.back().moment == Moment{MomentKind::place, placed});
    const int before = board.count(MomentKind::flip);
    board.wait(turn_seconds(turned));
    CHECK(board.count(MomentKind::flip) == before + disc_count(turned.flipped));
}

TEST_CASE("time that does not pass moves no effect") {
    Board board;
    REQUIRE(board.place(sq("d3")));
    for (const double elapsed :
         {0.0, -1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
        board.effects.advance(elapsed, board.table, full);
        CHECK(board.effects.moments().empty());
        CHECK(board.disc(sq("d4")).side == Side::white);
        CHECK(board.disc(sq("d4")).open == 1);
    }
}

TEST_CASE("each moment has one sound, and discs that turn together share theirs") {
    kinetra_lab::SoundCues cues(std::make_shared<kinetra::SoundSettings>());
    const std::array moments{Moment{MomentKind::place, 1}, Moment{MomentKind::flip, 2, 1},
                             Moment{MomentKind::flip, 9, 1}, Moment{MomentKind::flip, 3, 2}};
    play_moments(moments, cues);
    REQUIRE(cues.pending().size() == 3);
    CHECK(cues.pending()[2].effect.tones[0].start_hz > cues.pending()[1].effect.tones[0].start_hz);
    for (const auto kind : {MomentKind::pass, MomentKind::won, MomentKind::lost, MomentKind::drew}) {
        const auto before = cues.pending().size();
        play_moments(std::array{Moment{kind}}, cues);
        CHECK(cues.pending().size() == before + 1);
    }
}

TEST_CASE("the end screen says won, lost or drew with the final count, for both colors") {
    for (const Side human : {Side::black, Side::white}) {
        constexpr std::array titles{"YOU WON", "YOU LOST", "YOU DREW"};
        const auto matches = ended_matches(human);
        for (std::size_t at = 0; at < matches.size(); ++at) {
            const auto screen = end_screen_of(matches[at]);
            CHECK(screen.title == titles[at]);
            CHECK(screen.card == end_screen_card);
            const auto &figures = std::get<kinetra::ui::EndFigures>(screen.sections.at(0)).figures;
            REQUIRE(figures.size() == 2);
            CHECK(figures[0].label == "YOU");
            CHECK(figures[0].value == std::to_string(disc_count(matches[at].position().of(human))));
            CHECK(figures[1].label == "RANDOM");
            CHECK(figures[1].value == std::to_string(disc_count(matches[at].position().of(opponent(human)))));
        }
        CHECK(end_screen_of(matches[2]).subtitle == "You and RANDOM have the same number of discs.");
    }
}

TEST_CASE("a turn lasts from 0.32 s for a neighbor to 0.67 s across the board, in every direction") {
    CHECK(turn_seconds({}) == 0);
    for (const auto &[from, columns, rows] :
         {std::array{0, 1, 0}, std::array{7, -1, 0}, std::array{0, 0, 1}, std::array{56, 0, -1},
          std::array{0, 1, 1}, std::array{63, -1, -1}, std::array{7, -1, 1}, std::array{56, 1, -1}}) {
        CAPTURE(from);
        const auto at = [from, columns, rows](int steps) {
            return static_cast<Square>(from + steps * (rows * board_side + columns));
        };
        Turned turned{.move = Move{at(0)}};
        for (int steps = 1; steps <= board_side - 2; ++steps) {
            CHECK(steps_between(at(0), at(steps)) == steps);
            turned.flipped |= square_bit(at(steps));
            CHECK(turn_seconds(turned) == doctest::Approx(0.32 + 0.07 * (steps - 1)));
        }
    }
}

TEST_CASE(
    "the opponent moves half a second after the last disc lies still, and a pass is told for a second") {
    int answers = 0, passes = 0;
    for (const Opponent opponent : {Opponent::random, Opponent::greedy, Opponent::alpha_beta})
        for (const Side human : {Side::black, Side::white})
            for (const auto &motion : {full, calm}) {
                CAPTURE(card_of(opponent).name);
                Board board({.seed = 1, .opponent = opponent, .human = human}, motion);
                const auto still = [&board] {
                    const Bitboard discs = ~board.table.match().position().empty();
                    for (Square square = 0; square < square_count; ++square)
                        if (const DiscPose pose = board.disc(square);
                            (discs & square_bit(square)) != 0 &&
                            (pose.open < 1 || pose.marked || pose.flight))
                            return false;
                    return true;
                };
                int still_frames = 0;
                while (board.table.stage() != Stage::over) {
                    const Stage stage = board.table.stage();
                    const auto moves = board.table.match().moves().size();
                    if (stage == Stage::choosing) {
                        REQUIRE(board.place(board.first_choice()));
                        still_frames = 0;
                        continue;
                    }
                    still_frames = still() ? still_frames + 1 : 0;
                    board.frame();
                    if (board.table.match().moves().size() == moves)
                        continue;
                    REQUIRE(still_frames > 0);
                    if (stage == Stage::passing) {
                        ++passes;
                        REQUIRE(still_frames * frame_seconds >= 1);
                    } else if (moves > 0) {
                        ++answers;
                        REQUIRE(still_frames * frame_seconds >= 0.5 - frame_seconds);
                        REQUIRE(still_frames * frame_seconds <= 0.5 + 2 * frame_seconds);
                    }
                    still_frames = 0;
                }
            }
    CHECK(answers > 100);
    CHECK(passes > 0);
}

TEST_CASE("a pass and a result are told in the frame in which the last disc lies still") {
    int passes = 0, results = 0;
    for (std::uint32_t seed = 0; seed < 12; ++seed) {
        CAPTURE(seed);
        Board board({.seed = seed});
        std::vector<double> lengths;
        while (board.table.stage() != Stage::over) {
            const auto moves = board.table.match().moves().size();
            if (board.table.stage() == Stage::choosing)
                REQUIRE(board.place(board.first_choice()));
            else
                board.frame();
            if (board.table.match().moves().size() != moves)
                lengths.push_back(turn_seconds(board.table.newest_turn()));
        }
        board.wait(longest_turn_seconds);
        for (const auto &[moment, turn, at] : board.heard) {
            if (moment.kind == MomentKind::place || moment.kind == MomentKind::flip)
                continue;
            (moment.kind == MomentKind::pass ? passes : results) += 1;
            const double length = lengths.at(turn - 1);
            REQUIRE(length > 0);
            CHECK(at >= length - 1e-9);
            CHECK(at < length + 2 * frame_seconds);
        }
    }
    CHECK(passes > 0);
    CHECK(results == 12);
}

TEST_CASE("calm mode switched on and off in the middle of turns changes no move and no moment") {
    Board steady({.seed = 1}), switched({.seed = 1});
    play_out(steady);
    int frames = 0;
    while (switched.table.stage() != Stage::over) {
        switched.motion = frames++ / 5 % 2 == 0 ? full : calm;
        if (switched.table.stage() == Stage::choosing)
            REQUIRE(switched.place(switched.first_choice()));
        else
            switched.frame();
    }
    switched.wait(longest_turn_seconds + end_hold_seconds);
    CHECK(switched.table.match().moves() == steady.table.match().moves());
    REQUIRE(switched.heard.size() == steady.heard.size());
    for (std::size_t at = 0; at < steady.heard.size(); ++at) {
        CAPTURE(at);
        CHECK(switched.heard[at].moment == steady.heard[at].moment);
        CHECK(switched.heard[at].turn == steady.heard[at].turn);
        CHECK(switched.heard[at].at == steady.heard[at].at);
    }
}

TEST_CASE("calm mode switched on half way through a flip shows the new side at once, with its ring") {
    Board board;
    REQUIRE(board.place(sq("d3")));
    board.wait(first_flip_seconds + flip_seconds / 4);
    REQUIRE(board.disc(sq("d4")).side == Side::white);
    REQUIRE(board.disc(sq("d4")).open < 1);
    board.motion = calm;
    CHECK(board.disc(sq("d4")).side == Side::black);
    CHECK(board.disc(sq("d4")).open == 1);
    CHECK(board.disc(sq("d4")).marked);
    board.frame();
    const float ring = board.effects.ring_scale(sq("c3"));
    CHECK(ring == 1);
    board.wait(turn_seconds(board.table.newest_turn()));
    CHECK_FALSE(board.disc(sq("d4")).marked);
    CHECK(board.effects.ring_scale(sq("c3")) == ring);
}

TEST_CASE("calm mode switched on while sparks fly clears them at once, also while the game stands still") {
    for (const double elapsed : {0.0, frame_seconds}) {
        CAPTURE(elapsed);
        Board board;
        REQUIRE(board.place(sq("d3")));
        board.frame();
        REQUIRE(board.effects.sparks().size() > 0);
        board.effects.advance(elapsed, board.table, calm);
        CHECK(board.effects.sparks().empty());
    }
}
