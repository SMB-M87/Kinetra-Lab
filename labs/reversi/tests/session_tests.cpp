#include "reversi/presentation/layout.h"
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

    Player(Vec2 viewport, MatchSettings settings)
        : session(create_session(settings)), touch{.session = *session, .camera = {}},
          layout(layout_for(viewport)) {
        touch.camera.viewport = viewport;
        touch.frames(1);
    }
    const Table &table() const { return session->table(); }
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
