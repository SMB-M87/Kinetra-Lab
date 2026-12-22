#include "capture/scenes/reversi.h"
#include "capture/scenes/scenes.h"
#include "capture/stage.h"

#include "reversi/insight.h"
#include "reversi/ladder.h"
#include "reversi/match.h"
#include "reversi/opponents.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/session.h"
#include "reversi/review.h"

#include <kinetra/runtime/engine.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using reversi::Match;
using reversi::MatchSettings;
using reversi::Opponent;
using reversi::Side;

constexpr int width = 960, height = 540;

struct Filming {
    std::filesystem::path output;
    kinetra::Runtime runtime{"Reversi capture check", width, height};
    capture::Stage stage;

    explicit Filming(const std::string &scene)
        : output(std::filesystem::temp_directory_path() /
                 ("kinetra-capture-reversi-" + scene + "-" +
                  std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))),
          stage(runtime, output, scene) {
        std::filesystem::remove_all(output);
        std::filesystem::create_directories(output);
    }
    ~Filming() {
        std::error_code ignored;
        std::filesystem::remove_all(output, ignored);
    }
    Filming(const Filming &) = delete;
    Filming &operator=(const Filming &) = delete;

    const Match &match() const { return stage.reversi().table().match(); }
    std::ptrdiff_t pictures() const {
        return std::ranges::count_if(std::filesystem::directory_iterator(stage.clip_directory()),
                                     [](const auto &file) { return file.path().extension() == ".png"; });
    }
    std::string framerate() const {
        std::ifstream in(stage.clip_directory() / "framerate");
        std::string rate;
        in >> rate;
        return rate;
    }
};

void play_scene(Filming &filming, const std::string &name) {
    const std::vector<std::string> names{name};
    capture::select_scenes(names).front()->script(filming.stage);
}

struct BoardPicture {
    std::size_t moves{};
    reversi::Ladder ladder;
};

BoardPicture board_picture() {
    Filming filming("reversi");
    play_scene(filming, "reversi");
    return {filming.match().moves().size(), filming.stage.reversi().ladder()};
}

Match greedy_game(MatchSettings settings) {
    Match match(settings);
    while (match.turn() != reversi::Turn::over)
        match.play(match.turn() == reversi::Turn::opponent
                       ? match.opponent_answer().move
                       : reversi::answer(Opponent::greedy, match.position(), settings.seed).move);
    return match;
}

bool can_give_a_corner_away(const Match &match) {
    for (reversi::Square square = 0; square < reversi::square_count; ++square) {
        if ((match.choices() & reversi::square_bit(square)) == 0)
            continue;
        Match tried = match;
        tried.play({square});
        if (tried.turn() != reversi::Turn::opponent || tried.must_pass())
            continue;
        const auto answer = tried.opponent_answer().move.square;
        if (answer == 0 || answer == 7 || answer == 56 || answer == 63)
            return true;
    }
    return false;
}

std::optional<std::size_t> first_corner_to_give_away(const Match &played) {
    Match match(played.settings());
    for (const auto &move : played.moves()) {
        if (match.turn() == reversi::Turn::human && can_give_a_corner_away(match))
            return match.moves().size();
        match.play(move);
    }
    return std::nullopt;
}

std::string media_guide() {
    std::ifstream in(std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / "docs/media/README.md");
    return {std::istreambuf_iterator<char>(in), {}};
}
}

TEST_CASE("play_reversi_until stops at your turn after exactly the moves asked, against every opponent") {
    for (std::size_t card = 0; card < reversi::opponent_count; ++card) {
        const auto opponent = static_cast<Opponent>(card);
        CAPTURE(reversi::card_of(opponent).name);
        for (const auto &[human, moves] :
             {std::pair{Side::black, std::size_t{0}}, std::pair{Side::black, std::size_t{6}},
              std::pair{Side::white, std::size_t{1}}, std::pair{Side::white, std::size_t{7}}}) {
            CAPTURE(moves);
            Filming filming("until");
            filming.stage.start_reversi({.seed = 3, .opponent = opponent, .human = human});
            capture::play_reversi_until(filming.stage, moves);
            CHECK(filming.stage.reversi().table().stage() == reversi::Stage::choosing);
            REQUIRE(std::ranges::none_of(filming.match().moves(), &reversi::Move::is_pass));
            CHECK(filming.match().moves().size() == moves);
        }
    }
}

TEST_CASE("play_reversi_until plays the same game for the same seed, and no move once it is there") {
    std::vector<reversi::Move> first;
    for (int run = 0; run < 2; ++run) {
        Filming filming("again");
        filming.stage.start_reversi({.seed = 8, .opponent = Opponent::random});
        capture::play_reversi_until(filming.stage, 12);
        const auto moves = filming.match().moves();
        capture::play_reversi_until(filming.stage, 4);
        CHECK(filming.match().moves() == moves);
        if (run == 0)
            first = moves;
        else
            CHECK(moves == first);
    }
}

TEST_CASE("play_reversi_until refuses a number of moves the game never reaches") {
    Filming filming("too-many");
    filming.stage.start_reversi({.seed = 1, .opponent = Opponent::random});
    CHECK_THROWS_AS(capture::play_reversi_until(filming.stage, 1000), std::runtime_error);
}

TEST_CASE("start_reversi keeps the earlier games in the ladder and in YOUR GAMES, newest first") {
    const std::vector<Match> games{
        greedy_game({.seed = 1, .opponent = Opponent::random}),
        greedy_game({.seed = 2, .opponent = Opponent::strategist}),
        greedy_game({.seed = 3, .opponent = Opponent::strategist, .human = Side::white})};
    Filming filming("earlier");
    filming.stage.start_reversi({.seed = 9}, games);
    filming.stage.step();
    reversi::Ladder expected;
    for (const auto &game : games)
        expected.record(game.settings().opponent, game.result().value());
    CHECK(filming.stage.reversi().ladder() == expected);
    CHECK(filming.match().moves().empty());
    filming.stage.press(kinetra::Key::g);
    filming.stage.step();
    const auto *screen = filming.stage.reversi().games();
    REQUIRE(screen);
    CHECK(screen->listed().size() == games.size());
    REQUIRE(screen->shown());
    CHECK(screen->shown()->match.settings() == games.back().settings());
    CHECK(screen->shown()->match.moves() == games.back().moves());
    CHECK(screen->shown()->date == "2026-12-21");

    filming.stage.start_reversi({.seed = 9});
    CHECK(filming.stage.reversi().ladder() == reversi::Ladder{});
}

TEST_CASE("start_reversi refuses an earlier game that is not over, and reversi() another lab") {
    Filming filming("refused");
    CHECK_THROWS_AS(filming.stage.reversi(), std::logic_error);
    const std::vector<Match> unfinished{Match{MatchSettings{}}};
    CHECK_THROWS_AS(filming.stage.start_reversi({}, unfinished), std::logic_error);
    filming.stage.start_reversi({});
    CHECK_NOTHROW(filming.stage.reversi());
    filming.stage.start(launcher::Variant::demo);
    CHECK_THROWS_AS(filming.stage.reversi(), std::logic_error);
}

TEST_CASE(
    "record_until films until it is done or the limit is reached, at 15 or for a film 30 frames a second") {
    for (const bool film : {false, true}) {
        CAPTURE(film);
        Filming filming("record");
        filming.stage.start_reversi({});
        if (film)
            filming.stage.film();
        CHECK(filming.stage.frames_per_second() == (film ? 30 : 15));
        int asked = 0;
        const auto script = [&asked](int frame) { CHECK(frame == asked++); };
        filming.stage.record_until(10, script, [&asked] { return asked == 3; });
        CHECK(asked == 3);
        CHECK(filming.pictures() == 3);
        CHECK(std::filesystem::exists(filming.stage.clip_directory() / "frame-0003.png"));
        CHECK(filming.framerate() == (film ? "30" : "15"));
        asked = 0;
        filming.stage.record_until(5, script, [] { return false; });
        CHECK(asked == 5);
        CHECK(filming.pictures() == 5);
    }
}

TEST_CASE("a film shows the opponent think as long as a clip does") {
    std::vector<double> seconds;
    for (const bool film : {false, true}) {
        Filming filming("speed");
        filming.stage.start_reversi({.seed = 3, .opponent = Opponent::random});
        filming.stage.step();
        if (film)
            filming.stage.film();
        const auto layout = reversi::layout_for(filming.stage.viewport());
        const auto &table = filming.stage.reversi().table();
        reversi::Square square = 0;
        while ((filming.match().choices() & reversi::square_bit(square)) == 0)
            ++square;
        filming.stage.click(layout.square(square).center());
        filming.stage.step();
        REQUIRE(table.stage() == reversi::Stage::thinking);
        filming.stage.record_until(
            600, [](int) {}, [&table] { return table.stage() == reversi::Stage::choosing; });
        seconds.push_back(double(filming.pictures()) / std::stoi(filming.framerate()));
    }
    CHECK(seconds.front() > reversi::thinking_seconds);
    CHECK(seconds.back() == doctest::Approx(seconds.front()).epsilon(0.1));
}

TEST_CASE("the board pictures show the number of moves the media guide tells") {
    REQUIRE(media_guide().find("Reversi against STRATEGIST after sixteen moves") != std::string::npos);
    Filming filming("reversi");
    play_scene(filming, "reversi");
    CHECK(filming.stage.reversi().table().stage() == reversi::Stage::choosing);
    CHECK(filming.match().settings().opponent == Opponent::strategist);
    CHECK(filming.match().moves().size() == 16);
}

TEST_CASE("reversi-look-inside shows your moves with a hint") {
    Filming filming("reversi-look-inside");
    play_scene(filming, "reversi-look-inside");
    const auto &insight = filming.stage.reversi().insight();
    CHECK(insight.view() == reversi::View::your_moves);
    REQUIRE(insight.hint());
    CHECK(insight.hint()->by == Opponent::solver);
}

TEST_CASE("reversi-games shows the costliest move the media guide tells") {
    Filming filming("reversi-games");
    play_scene(filming, "reversi-games");
    const auto *screen = filming.stage.reversi().games();
    REQUIRE(screen);
    REQUIRE(screen->shown());
    REQUIRE(screen->review());
    REQUIRE(screen->replay());
    const auto &match = screen->shown()->match;
    CHECK(match.result() == reversi::Result::lost);
    const auto costliest = screen->review()->costliest();
    REQUIRE(costliest);
    CHECK(screen->replay()->step() == *costliest);
    const auto &judgement = screen->review()->of_move(*costliest);
    REQUIRE(judgement);
    CHECK(judgement->exact);
    const auto human = match.settings().human;
    const auto text = "lost " + std::to_string(reversi::disc_count(match.position().of(human))) + " to " +
                      std::to_string(reversi::disc_count(match.position().of(reversi::opponent(human)))) +
                      ": at move " + std::to_string(*costliest) + ", " +
                      reversi::square_name(judgement->best.square) + " was better by " +
                      std::to_string(judgement->lost) + " discs";
    CAPTURE(text);
    CHECK(media_guide().find(text) != std::string::npos);
}

TEST_CASE("the take-back clips give away the first corner of the game, and take that disc back") {
    for (const std::string name : {"reversi-clip", "reversi-take-back-clip"}) {
        CAPTURE(name);
        Filming filming(name);
        play_scene(filming, name);
        const auto &match = filming.match();
        CHECK(match.take_backs() == 1);
        const auto first = first_corner_to_give_away(match);
        REQUIRE(first);
        CHECK(match.moves().size() == *first + 2);
        CHECK(filming.framerate() == (name == "reversi-clip" ? "15" : "30"));
    }
}

TEST_CASE("the shots of the v0.3.0 video end where their story ends") {
    SUBCASE("turn: three turns of yours, each answered") {
        const auto before = board_picture().moves;
        Filming filming("reversi-turn-clip");
        play_scene(filming, "reversi-turn-clip");
        CHECK(filming.match().moves().size() == before + 6);
    }
    SUBCASE("inside: your moves with a hint") {
        Filming filming("reversi-inside-clip");
        play_scene(filming, "reversi-inside-clip");
        CHECK(filming.stage.reversi().insight().view() == reversi::View::your_moves);
        CHECK(filming.stage.reversi().insight().hint());
    }
    SUBCASE("ladder: a game won, counted, and a new one") {
        const auto earlier = board_picture().ladder.tally(Opponent::minimax);
        Filming filming("reversi-ladder-clip");
        play_scene(filming, "reversi-ladder-clip");
        const auto now = filming.stage.reversi().ladder().tally(Opponent::minimax);
        CHECK(now == reversi::Tally{earlier.won + 1, earlier.drawn, earlier.lost});
        CHECK(filming.match().moves().empty());
        CHECK(filming.match().turn() == reversi::Turn::human);
    }
    SUBCASE("look back: three moves past the costliest") {
        Filming filming("reversi-look-back-clip");
        play_scene(filming, "reversi-look-back-clip");
        const auto *screen = filming.stage.reversi().games();
        REQUIRE(screen);
        REQUIRE(screen->review());
        REQUIRE(screen->review()->costliest());
        REQUIRE(screen->replay());
        CHECK(screen->replay()->step() == *screen->review()->costliest() + 3);
    }
}
