#include "reversi/presentation/end_screen.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/theme.h"
#include "reversi/testing/positions.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/explain_mode.h>

#include <doctest/doctest.h>

#include <bit>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

using namespace reversi;
using kinetra::Vec2;
using kinetra_lab::testing::TouchSession;
using reversi::testing::sq;
namespace ui = kinetra::ui;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};

struct Player {
    std::unique_ptr<Session> session;
    TouchSession touch;
    Layout layout;

    Player(Vec2 viewport, MatchSettings settings, bool calm = false)
        : session(create_session(settings, memory(calm))), touch{.session = *session, .camera = {}},
          layout(layout_for(viewport)) {
        touch.camera.viewport = viewport;
        touch.frames(1);
    }
    static std::shared_ptr<kinetra_lab::GuideMemory> memory(bool calm) {
        auto made = std::make_shared<kinetra_lab::GuideMemory>();
        made->accessibility->calm = calm;
        return made;
    }
    const Table &table() const { return session->table(); }
    void wait(double seconds) { touch.frames(static_cast<int>(seconds / touch.step) + 1); }
    void reach_end_screen() {
        int frames = 0;
        while (!session->end_screen()) {
            REQUIRE(++frames < 1000);
            touch.frames(1);
        }
    }
    void click(Vec2 point) {
        touch.input.move_to(point).click();
        touch.frames(1);
    }
    void tap(Vec2 point) {
        touch.input.touch_tap(1, point);
        touch.frames(1);
    }
    Vec2 center(Square square) const { return layout.square(square).center(); }
    int unexplained() const {
        const auto missing = ui::unexplained(session->explained(), session->cards());
        for (const auto &entry : missing)
            MESSAGE("no card for '" << entry.card << "'");
        return static_cast<int>(missing.size());
    }
};

template <class Press> void play_a_game(Player &player, Press press) {
    int frames = 0;
    while (player.table().stage() != Stage::over) {
        REQUIRE(++frames < 100000);
        if (player.table().stage() == Stage::choosing) {
            const auto before = player.table().match().moves().size();
            press(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
            REQUIRE(player.table().match().moves().size() == before + 1);
        } else {
            player.touch.frames(1);
        }
    }
}
}

TEST_CASE("a whole game is played by mouse, by tap, and gives the same game") {
    const MatchSettings settings{.seed = 4};
    Player mouse(desktop, settings), finger(phone, settings);
    play_a_game(mouse, [&](Vec2 point) { mouse.click(point); });
    play_a_game(finger, [&](Vec2 point) { finger.tap(point); });
    CHECK(mouse.table().match().moves() == finger.table().match().moves());
    CHECK(mouse.session->status().find(" to ") != std::string::npos);
}

TEST_CASE("the game is the same at any frame rate") {
    Player fast(desktop, {.seed = 4}), slow(desktop, {.seed = 4});
    slow.touch.step = 0.25;
    play_a_game(fast, [&](Vec2 point) { fast.click(point); });
    play_a_game(slow, [&](Vec2 point) { slow.click(point); });
    CHECK(fast.table().match().moves() == slow.table().match().moves());
}

TEST_CASE("NEW GAME answers a click, a tap and R") {
    Player player(phone, {.seed = 4});
    const auto seed = [&] { return player.table().match().settings().seed; };
    const auto place = [&] {
        player.tap(player.center(sq("d3")));
        REQUIRE(player.table().match().moves().size() == 1);
    };
    place();
    player.click(player.layout.actions.center());
    CHECK(player.table().match().moves().empty());
    CHECK(seed() == 5);
    place();
    player.tap(player.layout.actions.center());
    CHECK(player.table().match().moves().empty());
    CHECK(seed() == 6);
    place();
    player.touch.input.tap(kinetra::Key::r);
    player.touch.frames(1);
    CHECK(player.table().match().moves().empty());
    CHECK(seed() == 7);
}

TEST_CASE("a press that takes something clicks, a press that does nothing is silent") {
    Player player(phone, {.seed = 4});
    player.tap(player.center(sq("a1")));
    CHECK(player.session->sounds().empty());
    player.tap(player.center(sq("d3")));
    CHECK(player.session->sounds().size() == 1);
}

TEST_CASE("a finger that drags over the board places no disc") {
    Player player(phone, {.seed = 4});
    player.touch.input.touch_down(1, player.center(sq("a3")));
    player.touch.frames(2);
    player.touch.input.touch_move(1, player.center(sq("d3")));
    player.touch.frames(2);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    CHECK(player.table().match().moves().empty());
}

TEST_CASE("the settings panel holds the game, and no press reaches the board behind it") {
    Player player(desktop, {.seed = 4});
    player.click(player.center(sq("d3")));
    REQUIRE(player.table().stage() == Stage::thinking);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(200);
    CHECK(player.touch.shows("reversi.settings.panel"));
    CHECK(player.unexplained() == 0);
    CHECK(player.table().stage() == Stage::thinking);
    player.click(player.layout.actions.center());
    CHECK(player.table().match().moves().size() == 1);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(200);
    CHECK(player.table().stage() == Stage::choosing);
}

TEST_CASE("explain mode has a card for everything drawn and places no disc") {
    for (const Vec2 viewport : {desktop, phone}) {
        Player player(viewport, {.seed = 4});
        player.tap(player.center(sq("d3")));
        player.touch.frames(60);
        REQUIRE(player.table().stage() == Stage::choosing);
        for (const char *card :
             {"reversi.board.squares", "reversi.board.disc", "reversi.board.newest_disc",
              "reversi.board.legal_move", "reversi.hud.score", "reversi.hud.turn", "reversi.hud.new_game",
              "reversi.hud.help", "reversi.settings.settings_button"})
            CHECK_MESSAGE(player.touch.shows(card), card);
        CHECK(player.unexplained() == 0);
        player.touch.tap_help();
        REQUIRE(player.session->explaining());
        const auto moves = player.table().match().moves().size();
        player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        player.tap(player.layout.actions.center());
        CHECK(player.table().match().moves().size() == moves);
        CHECK(player.table().match().settings().seed == 4);
        player.touch.tap_help();
        player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        CHECK(player.table().match().moves().size() == moves + 1);
    }
}

TEST_CASE("the longest lines fit their places on a phone and a desktop") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const Layout layout = layout_for(viewport);
        const float scale = kinetra::DebugMenu::scale(viewport);
        const auto width = [&](ui::TextRole role, std::string_view text) {
            return ui::text_width(theme(), role, text) * scale;
        };
        for (const auto &opponent : opponent_cards)
            for (const char *said : {" has no move: it passes", " wins, 64 to 0", " is thinking"})
                CHECK(width(ui::TextRole::heading, std::string(opponent.name) + said) <=
                      layout.status.size.x);
        CHECK(width(ui::TextRole::heading, "You have no move: you pass") <= layout.status.size.x);
    }
}

TEST_CASE("the same presses give the same game with and without effects, in a hurry and at ease") {
    const MatchSettings settings{.seed = 4};
    Table plain(settings);
    while (plain.stage() != Stage::over)
        if (plain.stage() == Stage::choosing)
            plain.place(static_cast<Square>(std::countr_zero(plain.match().choices())));
        else
            plain.advance(1.0 / 60);
    Player hurried(desktop, settings), at_ease(desktop, settings), calm(phone, settings, true);
    play_a_game(hurried, [&](Vec2 point) { hurried.click(point); });
    play_a_game(at_ease, [&](Vec2 point) {
        at_ease.wait(longest_turn_seconds);
        at_ease.click(point);
    });
    play_a_game(calm, [&](Vec2 point) { calm.tap(point); });
    CHECK(hurried.table().match().moves() == plain.match().moves());
    CHECK(at_ease.table().match().moves() == plain.match().moves());
    CHECK(calm.table().match().moves() == plain.match().moves());
}

TEST_CASE("a press on a legal square is taken at once while discs still fly or turn over") {
    for (const Vec2 viewport : {desktop, phone}) {
        Player player(viewport, {.seed = 4});
        const auto &motion = theme().motion;
        REQUIRE(player.session->effects().disc(sq("e5"), player.table(), motion).flight);
        player.tap(player.center(sq("d3")));
        CHECK(player.table().match().moves().size() == 1);
        CHECK_FALSE(player.session->effects().disc(sq("e5"), player.table(), motion).flight);
        const auto waiting = player.table().match().choices();
        player.tap(player.center(static_cast<Square>(std::countr_zero(waiting))));
        CHECK_MESSAGE(player.table().match().moves().size() == 1, "the opponent's turn takes no press");
        int frames = 0;
        while (player.table().stage() == Stage::thinking) {
            REQUIRE(++frames < 1000);
            player.touch.frames(1);
        }
        REQUIRE(player.table().stage() == Stage::choosing);
        player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        CHECK(player.table().match().moves().size() == 3);
    }
}

TEST_CASE("the end screen comes after the last discs turned, and a press on it starts one new game") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4});
        play_a_game(player, [&](Vec2 point) { player.tap(point); });
        CHECK(player.session->end_screen() == nullptr);
        const auto seed = [&] { return player.table().match().settings().seed; };
        const double wait = turn_seconds(player.table().newest_turn()) + end_hold_seconds;
        player.touch.frames(static_cast<int>(wait * 60) - 2);
        CHECK(player.session->end_screen() == nullptr);
        player.touch.frames(4);
        REQUIRE(player.session->end_screen() != nullptr);
        CHECK(player.touch.shows(end_screen_card));
        CHECK(player.unexplained() == 0);
        player.tap(viewport / 2);
        CHECK_MESSAGE(seed() == 4, "a press at once is not meant for the end screen");
        player.wait(1);
        player.touch.tap_help();
        REQUIRE(player.session->explaining());
        player.tap(viewport / 2);
        CHECK(seed() == 4);
        player.touch.tap_help();
        CHECK(seed() == 4);
        player.tap(player.layout.actions.center());
        CHECK(seed() == 5);
        CHECK(player.session->end_screen() == nullptr);
        CHECK(player.table().stage() == Stage::choosing);
        CHECK(player.table().match().moves().empty());
    }
}

TEST_CASE("Space, Enter and R leave the end screen, the settings panel holds it") {
    for (const auto key : {kinetra::Key::space, kinetra::Key::enter, kinetra::Key::r}) {
        Player player(desktop, {.seed = 4});
        play_a_game(player, [&](Vec2 point) { player.click(point); });
        player.reach_end_screen();
        player.wait(1);
        player.touch.input.tap(kinetra::Key::control);
        player.touch.frames(2);
        REQUIRE(player.touch.shows("reversi.settings.panel"));
        player.touch.input.tap(key);
        player.touch.frames(2);
        CHECK(player.table().match().settings().seed == 4);
        player.touch.input.tap(kinetra::Key::control);
        player.touch.frames(2);
        player.touch.input.tap(key);
        player.touch.frames(2);
        CHECK(player.table().match().settings().seed == 5);
        CHECK(player.session->end_screen() == nullptr);
    }
}
