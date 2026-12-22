#include "reversi/presentation/game_files.h"
#include "reversi/presentation/games_screen.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"
#include "reversi/presentation/session.h"
#include "reversi/testing/positions.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace reversi;
using kinetra::Key;
using kinetra::Vec2;
using reversi::testing::sq;
namespace ui = kinetra::ui;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr double frame = 1.0 / 60;

struct Player {
    std::shared_ptr<kinetra_lab::Store> store{std::make_shared<kinetra_lab::MemoryStore>()};
    std::unique_ptr<Session> session;
    kinetra_lab::testing::TouchSession touch;
    Layout layout;

    Player(Vec2 viewport, MatchSettings settings, std::shared_ptr<kinetra_lab::Store> kept = {})
        : store(kept ? std::move(kept) : std::make_shared<kinetra_lab::MemoryStore>()),
          session(create_session(settings, kinetra_lab::guide_memory(store, "reversi"))),
          touch{.session = *session, .camera = {}}, layout(layout_for(viewport)) {
        touch.camera.viewport = viewport;
        touch.frames(1);
    }
    const Table &table() const { return session->table(); }
    const Match &match() const { return table().match(); }
    const GamesScreen &games() const { return *session->games(); }
    void press(Vec2 point) {
        if (touch.camera.viewport.x == desktop.x)
            touch.input.move_to(point).click();
        else
            touch.input.touch_tap(1, point);
        touch.frames(1);
    }
    void key(Key key) {
        touch.input.tap(key);
        touch.frames(1);
    }
    void wait(double seconds) { touch.frames(static_cast<int>(seconds / touch.step) + 1); }
    void place() { press(layout.square(static_cast<Square>(std::countr_zero(match().choices()))).center()); }
    void reach(Stage stage) {
        for (int frames = 0; table().stage() != stage; ++frames) {
            REQUIRE(frames < 5000);
            touch.frames(1);
        }
    }
    void turn() {
        place();
        reach(Stage::choosing);
    }
};

Match lost_game(std::uint32_t seed = 4) {
    Match match({.seed = seed, .opponent = Opponent::alpha_beta});
    while (match.turn() != Turn::over)
        match.play(match.turn() == Turn::opponent ? match.opponent_answer().move
                                                  : testing::moves_of(match.position()).front());
    REQUIRE(match.result() == Result::lost);
    return match;
}

Match given_up_game() {
    Match match({.seed = 4, .opponent = Opponent::greedy});
    while (match.moves().size() < 10)
        match.play(match.turn() == Turn::opponent ? match.opponent_answer().move
                                                  : testing::moves_of(match.position()).front());
    match.give_up();
    return match;
}

std::shared_ptr<kinetra_lab::Store> store_with(const std::vector<Match> &matches) {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    int second = 0;
    for (const Match &match : matches)
        REQUIRE(
            keep_game(*store, saved_game(match, std::chrono::sys_seconds{std::chrono::seconds{++second}})));
    return store;
}

void look_back(Player &player) {
    player.key(Key::g);
    REQUIRE(player.session->games());
    for (int frames = 0; !player.games().review() || !player.games().review()->done(); ++frames) {
        REQUIRE(frames < 5000);
        player.touch.frames(1);
    }
}
}

TEST_CASE("TAKE BACK returns to your last turn by mouse, tap and U, in your turn and in the opponent's") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4, .opponent = Opponent::greedy});
        player.turn();
        const auto moves = player.match().moves();
        const Position position = player.match().position();
        for (const bool answered : {true, false})
            for (const bool by_key : {false, true}) {
                CAPTURE(answered);
                CAPTURE(by_key);
                player.wait(1);
                player.place();
                if (answered)
                    player.reach(Stage::choosing);
                else
                    REQUIRE(player.table().stage() == Stage::thinking);
                const int count = player.match().take_backs();
                by_key ? player.key(Key::u) : player.press(player.layout.take_back.center());
                CHECK(player.match().moves() == moves);
                CHECK(player.match().position() == position);
                CHECK(player.table().stage() == Stage::choosing);
                CHECK(player.match().take_backs() == count + 1);
                player.wait(2);
                CHECK(player.match().moves() == moves);
            }
    }
}

TEST_CASE(
    "a second press right after TAKE BACK takes nothing more, and a finger held over it places no disc") {
    for (const Vec2 viewport : {desktop, phone}) {
        Player player(viewport, {.seed = 4, .opponent = Opponent::greedy});
        player.turn();
        player.turn();
        player.wait(1);
        const Vec2 take_back = player.layout.take_back.center();
        player.press(take_back);
        player.press(take_back);
        CHECK(player.match().take_backs() == 1);
        CHECK(player.match().moves().size() == 2);
        player.wait(1);
        player.press(take_back);
        CHECK(player.match().take_backs() == 2);
        CHECK(player.match().moves().empty());
        player.wait(1);
        player.press(take_back);
        CHECK(player.match().take_backs() == 2);
    }
    Player player(phone, {.seed = 4, .opponent = Opponent::greedy});
    player.turn();
    player.touch.input.touch_down(1, player.layout.square(sq("d3")).center());
    player.touch.frames(1);
    player.key(Key::u);
    REQUIRE(player.match().moves().empty());
    player.wait(1);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    CHECK(player.match().moves().empty());
}

TEST_CASE("after a pass TAKE BACK returns to your last own disc, also while the pass is shown") {
    int shown = 0;
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        Player player(phone, {.seed = seed});
        std::size_t own = 0;
        for (int frames = 0; player.table().stage() != Stage::over; ++frames) {
            REQUIRE(frames < 20000);
            if (player.table().stage() == Stage::choosing) {
                own = player.match().moves().size();
                player.place();
            } else if (player.table().stage() == Stage::passing) {
                player.key(Key::u);
                REQUIRE(player.table().stage() == Stage::choosing);
                CHECK(player.match().moves().size() == own);
                CHECK(player.match().take_backs() == 1);
                ++shown;
                break;
            } else {
                player.touch.frames(1);
            }
        }
    }
    CHECK(shown > 0);
}

TEST_CASE("a game that is over takes nothing back, and the next game counts from none") {
    Player player(phone, {.seed = 4, .opponent = Opponent::greedy});
    player.turn();
    player.key(Key::u);
    player.turn();
    player.press(player.layout.give_up.center());
    REQUIRE(player.match().given_up());
    const auto moves = player.match().moves();
    player.key(Key::u);
    player.press(player.layout.take_back.center());
    CHECK(player.match().given_up());
    CHECK(player.match().moves() == moves);
    CHECK(player.match().take_backs() == 1);
    const auto games = load_games(*player.store);
    REQUIRE(games.size() == 1);
    CHECK(games[0].match.take_backs() == 1);
    CHECK(game_lines(games[0]).find("1 undone") != std::string::npos);
    player.wait(3);
    REQUIRE(player.session->end_screen());
    player.key(Key::u);
    CHECK(player.match().take_backs() == 1);
    player.key(Key::r);
    CHECK(player.match().take_backs() == 0);
    CHECK_FALSE(player.table().can_take_back());
    player.turn();
    player.press(player.layout.give_up.center());
    CHECK(load_games(*player.store).front().match.take_backs() == 0);
}

TEST_CASE("nothing is taken back behind the settings panel, in explain mode or over your games") {
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy});
    player.turn();
    for (const Key open : {Key::control, Key::g}) {
        player.key(open);
        player.key(Key::u);
        player.press(player.layout.take_back.center());
        CHECK(player.match().take_backs() == 0);
        player.key(open);
        player.wait(1);
    }
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.key(Key::u);
    CHECK(player.match().take_backs() == 0);
}

TEST_CASE("the view of the opponent and a hint show nothing of a move that was taken back") {
    Player player(desktop, {.seed = 4, .opponent = Opponent::minimax});
    player.turn();
    const Answer first = player.table().newest_answer()->answer;
    player.wait(1);
    player.turn();
    player.key(Key::v);
    player.key(Key::h);
    for (int frames = 0; !player.session->insight().hint(); ++frames) {
        REQUIRE(frames < 1000);
        player.touch.frames(1);
    }
    player.key(Key::u);
    CHECK_FALSE(player.session->insight().hint());
    REQUIRE(player.table().newest_answer());
    CHECK(player.table().newest_answer()->answer.move == first.move);
    REQUIRE(player.session->insight().shown());
    CHECK(player.session->insight().shown()->answer.move == first.move);
    CHECK(player.session->insight().on_board(player.table()));
    player.key(Key::u);
    CHECK_FALSE(player.table().newest_answer());
    CHECK_FALSE(player.session->insight().shown());
}

TEST_CASE("a take-back shows the discs at rest and makes only its click") {
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy});
    player.place();
    const auto placed = player.session->sounds().size();
    player.press(player.layout.take_back.center());
    CHECK(player.session->sounds().size() == placed + 1);
    player.wait(1);
    CHECK(player.session->sounds().size() == placed + 1);
    const ui::Motion motion{};
    for (const char *square : {"d4", "e4", "d5", "e5"}) {
        const DiscPose pose = player.session->effects().disc(sq(square), player.table(), motion);
        CHECK_FALSE(pose.flight);
        CHECK(pose.open == 1);
    }
}

TEST_CASE("your games judge each move, mark the costliest, and lead to it by mouse, tap and M") {
    const Match lost = given_up_game();
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4}, store_with({lost}));
        look_back(player);
        const GamesLayout places = games_layout(viewport);
        const Review &review = *player.games().review();
        const std::size_t costliest = review.costliest().value();
        CHECK(costliest_line(lost, review).starts_with("LOST AT MOVE " + std::to_string(costliest)));
        player.wait(1);
        for (const Vec2 elsewhere : {places.steps[0].center(), places.board.center(), places.filter.center(),
                                     places.chart.corner + Vec2{4, 30}}) {
            player.press(elsewhere);
            player.touch.input.tap(Key::m);
            player.touch.frames(1);
            CHECK(player.games().replay()->step() == costliest);
        }
        player.press(places.steps[0].center());
        player.press(places.about.center());
        CHECK(player.games().replay()->step() == costliest);
        CHECK(judgement_line(*player.games().replay(), review).find("better by ") != std::string::npos);
        player.press(places.about.center());
        CHECK(player.games().replay()->step() == costliest);
        player.touch.frames(1);
        const auto missing = ui::unexplained(player.session->explained(), player.session->cards());
        CHECK(missing.empty());
    }
}

TEST_CASE("while SOLVER still looks back, it says how far it is and marks nothing") {
    Player player(desktop, {.seed = 4}, store_with({lost_game()}));
    player.key(Key::g);
    player.wait(1);
    const Review &review = *player.games().review();
    REQUIRE_FALSE(review.done());
    CHECK(costliest_line(player.games().shown()->match, review) ==
          "SOLVER looks back: " + std::to_string(review.judged()) + " of " + std::to_string(review.moves()) +
              " moves");
    const std::size_t step = player.games().replay()->step();
    player.key(Key::m);
    player.press(games_layout(desktop).about.center());
    CHECK(player.games().replay()->step() == step);
    const std::size_t judged = review.judged();
    player.touch.tap_help();
    player.wait(3);
    CHECK(review.judged() <= judged + 1);
}

TEST_CASE("another game gets its own judgement, and the first keeps what was found") {
    Player player(desktop, {.seed = 4}, store_with({lost_game(4), lost_game(5)}));
    player.key(Key::g);
    player.wait(0.5);
    const std::size_t found = player.games().review()->judged();
    REQUIRE(found > 0);
    player.key(Key::down);
    player.touch.frames(2);
    REQUIRE(player.games().shown()->match.settings().seed == 4);
    CHECK(player.games().review()->judged() < found);
    player.key(Key::up);
    player.touch.frames(1);
    CHECK(player.games().review()->judged() >= found);
}

TEST_CASE("an estimate says about, an exact judgement does not") {
    const Match match = lost_game();
    Review review(match);
    while (!review.done())
        review.advance(nodes_per_frame);
    Replay replay(match);
    bool estimate = false, exact = false;
    for (std::size_t step = 1; step <= replay.last(); ++step) {
        replay.go_to(step);
        const Judgement judgement = review.of_move(step).value();
        const std::string line = judgement_line(replay, review);
        CAPTURE(line);
        const bool about =
            line.find("about") != std::string::npos || line.find("estimate") != std::string::npos;
        CHECK(about == !judgement.exact);
        (judgement.exact ? exact : estimate) = true;
    }
    CHECK(estimate);
    CHECK(exact);
}

TEST_CASE("a pass is told for a second on a still board, and no longer") {
    CHECK(pass_seconds({}) == doctest::Approx(1));
    Turned widest{.move = Move{sq("a1")}, .side = Side::black, .flipped = 0};
    for (const char *square : {"b1", "c1", "d1", "e1", "f1", "g1"})
        widest.flipped |= square_bit(sq(square));
    CHECK(pass_seconds(widest) == doctest::Approx(longest_pass_seconds));
    CHECK(longest_pass_seconds < 1.8 - frame);
}

TEST_CASE("a game played to its end with moves taken back counts once, and says how many were undone") {
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy});
    player.turn();
    player.key(Key::u);
    player.turn();
    player.turn();
    player.key(Key::g);
    REQUIRE(player.session->games());
    CHECK(player.games().listed().empty());
    player.key(Key::g);
    REQUIRE_FALSE(player.session->games());
    player.key(Key::u);
    REQUIRE(player.match().take_backs() == 2);
    REQUIRE(player.match().moves().size() == 2);
    for (int frames = 0; player.table().stage() != Stage::over; ++frames) {
        REQUIRE(frames < 20000);
        if (player.table().stage() == Stage::choosing)
            player.place();
        else
            player.touch.frames(1);
    }
    const Match ended = player.match();
    CHECK_FALSE(ended.given_up());
    for (int frames = 0; !player.session->end_screen(); ++frames) {
        REQUIRE(frames < 1000);
        player.touch.frames(1);
    }
    bool told = false;
    for (const auto &section : player.session->end_screen()->sections)
        if (const auto *notes = std::get_if<ui::EndNotes>(&section))
            for (const auto &line : notes->lines)
                told = told || line == "You took back 2 moves.";
    CHECK(told);
    CHECK(load_ladder(*player.store).ladder.tally(Opponent::greedy).games() == 1);
    const auto games = load_games(*player.store);
    REQUIRE(games.size() == 1);
    CHECK(games[0].match.moves() == ended.moves());
    CHECK(games[0].match.position() == ended.position());
    CHECK(games[0].match.result() == ended.result());
    CHECK(games[0].match.take_backs() == 2);
    CHECK(game_lines(games[0]).find(", 2 undone") != std::string::npos);
}
