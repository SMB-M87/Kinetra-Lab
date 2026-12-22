#include "reversi/presentation/insight.h"
#include "reversi/presentation/insight_view.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/theme.h"
#include "reversi/testing/positions.h"

#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/gestures.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace reversi;
using kinetra::Key;
using kinetra::Vec2;
using kinetra_lab::testing::TouchSession;
namespace ui = kinetra::ui;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr double step = 1.0 / 60;

Square first_choice(const Table &table) {
    return static_cast<Square>(std::countr_zero(table.match().choices()));
}

void wait_for_your_turn(Table &table) {
    int frames = 0;
    while (table.stage() != Stage::choosing) {
        REQUIRE(table.stage() != Stage::over);
        REQUIRE(++frames < 100000);
        table.advance(step);
    }
}

void play_turns(Table &table, int turns) {
    for (int turn = 0; turn < turns; ++turn) {
        REQUIRE(table.place(first_choice(table)));
        wait_for_your_turn(table);
    }
}

void check_same(const Answer &shown, const Answer &searched) {
    CHECK(shown.move == searched.move);
    CHECK(shown.value == searched.value);
    CHECK(shown.principal_variation == searched.principal_variation);
    CHECK(shown.depth == searched.depth);
    CHECK(shown.nodes == searched.nodes);
    CHECK(shown.cut_branches == searched.cut_branches);
    CHECK(shown.table_hits == searched.table_hits);
    CHECK(shown.proven == searched.proven);
    CHECK(std::ranges::equal(shown.values, searched.values, [](const auto &a, const auto &b) {
        return a.move == b.move && a.value == b.value;
    }));
}

void check_told(const Seen &seen, const Answer &searched) {
    const auto told = insight_counts(seen);
    CHECK(told[0].value == grouped_digits(searched.depth));
    CHECK(told[1].value == grouped_digits(searched.nodes));
    CHECK(told[2].value == grouped_digits(searched.cut_branches));
    CHECK(told[3].value == grouped_digits(searched.table_hits));
}

int frames_until_shown(Insight &insight, const Table &table) {
    int frames = 0;
    while (!insight.shown()) {
        REQUIRE(++frames < 10000);
        insight.advance(step, table);
    }
    return frames;
}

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
    void press(Key key) {
        touch.input.tap(key);
        touch.frames(1);
    }
    void tap(Vec2 point) {
        touch.input.touch_tap(1, point);
        touch.frames(1);
    }
    void wait_for_your_turn() {
        int frames = 0;
        while (table().stage() != Stage::choosing && table().stage() != Stage::over) {
            REQUIRE(++frames < 100000);
            touch.frames(1);
        }
    }
    void play_turn() {
        tap(layout.square(first_choice(table())).center());
        wait_for_your_turn();
    }
    void wait_until_shown() {
        int frames = 0;
        while (!session->insight().shown()) {
            REQUIRE(++frames < 10000);
            touch.frames(1);
        }
        touch.frames(1);
    }
    void collect_reachable(std::set<std::string> &cards) const {
        for (const ui::ExplainEntry &entry : session->explained().entries())
            if (const auto *found = ui::explained_at(session->explained(), entry.rect.center(), touch.camera))
                cards.insert(std::string(found->card));
        CHECK(ui::unexplained(session->explained(), session->cards()).empty());
    }
};
}

TEST_CASE("the view shows what the search of the opponent's last move returned") {
    for (const Opponent opponent :
         {Opponent::greedy, Opponent::minimax, Opponent::alpha_beta, Opponent::strategist}) {
        CAPTURE(card_of(opponent).name);
        Table table({.seed = 4, .opponent = opponent});
        Insight insight;
        insight.turn_view();
        insight.advance(step, table);
        CHECK(insight.view() == View::its_move);
        CHECK_FALSE(insight.shown());
        play_turns(table, 3);
        REQUIRE(table.place(first_choice(table)));
        const Match before = table.match();
        REQUIRE(before.turn() == Turn::opponent);
        const Answer searched = before.opponent_answer();
        wait_for_your_turn(table);
        insight.advance(step, table);
        REQUIRE(insight.shown());
        CHECK(insight.on_board(table));
        CHECK(insight.shown()->by == opponent);
        CHECK(insight.shown()->position == before.position());
        check_same(insight.shown()->answer, searched);
        check_told(*insight.shown(), searched);
        CHECK(insight_heading(*insight.shown(), View::its_move, Side::black) ==
              std::string(card_of(opponent).name) + " chose " + move_name(searched.move) + ": " +
                  value_text(searched, searched.value, Side::black));
        REQUIRE(table.place(first_choice(table)));
        insight.advance(step, table);
        CHECK_FALSE(insight.on_board(table));
    }
}

TEST_CASE("the view shows your moves as the opponent's own search values them, a part per frame") {
    for (const Side human : {Side::black, Side::white})
        for (const Opponent opponent : {Opponent::minimax, Opponent::strategist}) {
            CAPTURE(card_of(opponent).name);
            Table table({.seed = 4, .opponent = opponent, .human = human});
            wait_for_your_turn(table);
            play_turns(table, 2);
            Insight insight;
            insight.turn_view();
            insight.turn_view();
            insight.advance(step, table);
            const int frames = frames_until_shown(insight, table);
            const Answer searched = answer(opponent, table.match().position(), 0);
            check_same(insight.shown()->answer, searched);
            check_told(*insight.shown(), searched);
            CHECK(static_cast<std::uint64_t>(frames) ==
                  (searched.nodes + nodes_per_frame - 1) / nodes_per_frame);
            CHECK(insight.on_board(table));
        }
}

TEST_CASE("a hint is SOLVER's own answer, a part per frame, and ends with your turn") {
    Table table({.seed = 7, .opponent = Opponent::greedy});
    while (disc_count(table.match().position().empty()) > 10)
        play_turns(table, 1);
    Insight insight;
    insight.advance(step, table);
    REQUIRE(insight.ask_hint(table));
    CHECK_FALSE(insight.ask_hint(table));
    CHECK(insight.looking_for_hint());
    CHECK(status_line(table, insight) == "SOLVER looks for your move");
    insight.advance(0, table);
    int frames = 0;
    while (!insight.hint()) {
        REQUIRE(++frames < 10000);
        insight.advance(step, table);
    }
    const Answer searched = answer(Opponent::solver, table.match().position(), 0);
    check_same(insight.hint()->answer, searched);
    CHECK(static_cast<std::uint64_t>(frames) == (searched.nodes + nodes_per_frame - 1) / nodes_per_frame);
    CHECK(status_line(table, insight) == "SOLVER would play " + move_name(searched.move));
    CHECK_FALSE(insight.shown());
    insight.turn_view();
    insight.turn_view();
    REQUIRE(insight.shown());
    CHECK(insight.shown()->by == Opponent::solver);
    REQUIRE(table.place(searched.move.square));
    insight.advance(0, table);
    CHECK_FALSE(insight.hint());
    CHECK(status_line(table, insight) == status_line(table));
    if (table.stage() == Stage::thinking)
        CHECK_FALSE(insight.ask_hint(table));
}

TEST_CASE("looking inside and asking for hints changes no move") {
    const auto moves_of_a_game = [](bool looking) {
        Player player(desktop, {.seed = 4, .opponent = Opponent::alpha_beta});
        int turn = 0;
        while (player.table().stage() != Stage::over) {
            if (looking) {
                player.press(Key::v);
                if (disc_count(player.table().match().position().empty()) <= 8)
                    player.press(Key::h);
                player.touch.frames(++turn % 4);
            }
            player.play_turn();
        }
        return player.table().match().moves();
    };
    const auto closed = moves_of_a_game(false);
    CHECK(closed.size() > 40);
    CHECK(moves_of_a_game(true) == closed);
}

TEST_CASE("HINT and LOOK INSIDE answer a tap and their keys, and place no disc") {
    for (const Vec2 viewport : {desktop, phone}) {
        Player player(viewport, {.seed = 4, .opponent = Opponent::alpha_beta});
        const Insight &insight = player.session->insight();
        for (const View next : {View::its_move, View::your_moves, View::closed}) {
            player.tap(player.layout.look_inside.center());
            CHECK(insight.view() == next);
        }
        player.press(Key::v);
        CHECK(insight.view() == View::its_move);
        player.tap(player.layout.hint.center());
        CHECK(insight.looking_for_hint());
        CHECK(player.table().match().moves().empty());
        player.tap(player.layout.new_game.center());
        CHECK_FALSE(insight.looking_for_hint());
        CHECK(insight.view() == View::its_move);
        player.press(Key::h);
        CHECK(insight.looking_for_hint());
        player.tap(player.layout.square(first_choice(player.table())).center());
        REQUIRE(player.table().stage() == Stage::thinking);
        CHECK_FALSE(insight.looking_for_hint());
        player.tap(player.layout.hint.center());
        CHECK_FALSE(insight.looking_for_hint());
    }
}

TEST_CASE("the search for your moves stands still while you read in explain mode") {
    Player player(desktop, {.seed = 4, .opponent = Opponent::strategist});
    player.play_turn();
    player.press(Key::h);
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.touch.frames(600);
    CHECK(player.session->insight().looking_for_hint());
    player.press(Key::v);
    player.tap(player.layout.look_inside.center());
    CHECK(player.session->insight().view() == View::closed);
}

TEST_CASE("every card of the view is reached in explain mode, on a phone and a desktop") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        std::set<std::string> cards;
        Player player(viewport, {.seed = 4, .opponent = Opponent::strategist});
        player.press(Key::v);
        player.collect_reachable(cards);
        player.play_turn();
        player.touch.frames(1);
        player.collect_reachable(cards);
        player.press(Key::v);
        player.press(Key::h);
        player.collect_reachable(cards);
        player.wait_until_shown();
        player.touch.tap_help();
        REQUIRE(player.session->explaining());
        player.collect_reachable(cards);
        for (const ui::ExplainCard &card : player.session->cards().cards())
            if (card.id.starts_with("reversi.insight."))
                CHECK_MESSAGE(cards.contains(card.id), card.id);
        for (const char *card : {"reversi.board.corner", "reversi.hud.hint", "reversi.hud.look_inside"})
            CHECK_MESSAGE(cards.contains(card), card);
    }
}

TEST_CASE("the three buttons share their row, large enough for a finger, and their words fit") {
    const auto look = theme();
    for (float width = 320; width <= 2000; width += 24)
        for (float height = 390; height <= 1400; height += 22) {
            if (width < 844 && height < 568)
                continue;
            CAPTURE(width);
            CAPTURE(height);
            const Layout layout = layout_for({width, height});
            const float scale = kinetra::DebugMenu::scale({width, height});
            const std::array places{layout.new_game, layout.hint, layout.look_inside};
            for (std::size_t index = 0; index < places.size(); ++index) {
                REQUIRE(places[index].size.x >= kinetra::min_touch_target);
                REQUIRE(places[index].size.y >= kinetra::min_touch_target);
                REQUIRE(places[index].left() >= (index ? places[index - 1].right() : layout.actions.left()));
                REQUIRE(places[index].right() <= layout.actions.right() + 0.01f);
            }
            const auto fits = [&](std::string_view words, ui::Rect place) {
                return ui::text_width(look, ui::TextRole::body, words) * scale <= place.size.x;
            };
            REQUIRE(fits("NEW GAME", layout.new_game));
            REQUIRE(fits("HINT", layout.hint));
            for (const View view : {View::closed, View::its_move, View::your_moves})
                REQUIRE(fits(view_button_text(view), layout.look_inside));
        }
}

TEST_CASE("the longest heading and the longest answer to HINT fit their places") {
    const auto look = theme();
    const Move far{square_at(7, 7)};
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}, Vec2{960, 540}}) {
        CAPTURE(viewport.x);
        const Layout layout = layout_for(viewport);
        const auto width = [&](std::string_view text) {
            return ui::text_width(look, ui::TextRole::heading, text) * kinetra::DebugMenu::scale(viewport);
        };
        for (const Opponent by : {Opponent::alpha_beta, Opponent::strategist, Opponent::solver})
            for (const View view : {View::its_move, View::your_moves}) {
                const Seen seen{.by = by, .answer = {.move = far, .value = -64 * final_disc_value}};
                CHECK(width(insight_heading(seen, view, Side::black)) <= layout.insight.size.x);
            }
        CHECK(width("SOLVER looks for your move") <= layout.status.size.x);
        CHECK(width("SOLVER would play h8") <= layout.status.size.x);
    }
}
