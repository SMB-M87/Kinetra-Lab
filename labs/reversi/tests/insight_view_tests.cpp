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
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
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
    CHECK(insight.view() == View::closed);
    CHECK(insight.open());
    CHECK_FALSE(insight.on_board(table));
    insight.turn_view();
    insight.turn_view();
    CHECK(insight.on_board(table));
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

TEST_CASE("a finger that rests on the board while the view opens or closes places no disc" *
          doctest::test_suite("long")) {
    for (const Vec2 window : {Vec2{700, 700}, Vec2{616, 688}}) {
        CAPTURE(window.x);
        const Layout closed = layout_for(window), open = layout_for(window, true);
        REQUIRE(closed.board != open.board);
        int over_a_move = 0;
        for (const bool opens : {true, false})
            for (Square square = 0; square < square_count; ++square) {
                CAPTURE(opens);
                CAPTURE(static_cast<int>(square));
                Player player(window, {.seed = 4, .opponent = Opponent::greedy});
                if (!opens) {
                    player.press(Key::v);
                    player.press(Key::v);
                }
                player.touch.frames(40);
                const Vec2 finger = (opens ? closed : open).square(square).center();
                const auto after = (opens ? open : closed).square_at(finger);
                const Bitboard choices = player.table().match().choices();
                over_a_move += after && (choices & square_bit(*after)) != 0;
                player.touch.input.touch_down(1, finger);
                player.touch.frames(1);
                player.press(Key::v);
                player.touch.frames(40);
                player.touch.input.touch_up(1);
                player.touch.frames(2);
                REQUIRE(player.table().match().moves().empty());
            }
        CHECK(over_a_move > 0);
    }
}

TEST_CASE("a second tap where the view's button was places no disc, and a moment later the board answers") {
    int on_a_move = 0;
    for (const Vec2 window : {Vec2{700, 700}, Vec2{616, 688}, Vec2{640, 624}, Vec2{552, 560}}) {
        CAPTURE(window.x);
        const Layout closed = layout_for(window);
        const ui::Rect button = layout_for(window, true).look_inside;
        const auto move_under_button = [&](const Table &table) -> std::optional<Vec2> {
            for (Square square = 0; square < square_count; ++square) {
                const ui::Rect place = closed.square(square);
                const Vec2 spot{std::clamp(place.center().x, button.left() + 2, button.right() - 2),
                                std::clamp(place.center().y, button.top() + 2, button.bottom() - 2)};
                if ((table.match().choices() & square_bit(square)) != 0 && closed.square_at(spot) == square)
                    return spot;
            }
            return std::nullopt;
        };
        for (std::uint32_t seed = 1; seed <= 3; ++seed) {
            CAPTURE(seed);
            Player player(window, {.seed = seed, .opponent = Opponent::greedy});
            while (player.table().stage() == Stage::choosing && !move_under_button(player.table())) {
                const auto lowest = std::bit_width(player.table().match().choices()) - 1;
                player.tap(closed.square(static_cast<Square>(lowest)).center());
                player.wait_for_your_turn();
            }
            if (player.table().stage() != Stage::choosing)
                continue;
            ++on_a_move;
            const Vec2 spot = *move_under_button(player.table());
            player.press(Key::v);
            player.press(Key::v);
            player.touch.frames(40);
            const auto before = player.table().match().moves().size();
            player.tap(spot);
            REQUIRE(player.session->insight().view() == View::closed);
            player.touch.frames(8);
            player.tap(spot);
            player.touch.frames(2);
            REQUIRE(player.table().match().moves().size() == before);
            player.touch.frames(40);
            player.tap(spot);
            player.touch.frames(1);
            REQUIRE(player.table().match().moves().size() == before + 1);
        }
    }
    CHECK(on_a_move >= 4);
}

TEST_CASE("a finger that rests on the panel while the buttons of the game come back presses none of them") {
    for (const Vec2 window : {Vec2{360, 640}, Vec2{640, 360}}) {
        CAPTURE(window.x);
        const Layout closed = layout_for(window);
        REQUIRE(closed.board == layout_for(window, true).board);
        for (const ui::Rect button : {closed.new_game, closed.swap_color, closed.give_up}) {
            Player player(window, {.seed = 4, .opponent = Opponent::greedy});
            player.play_turn();
            const auto before = player.table().match().moves();
            player.press(Key::v);
            player.press(Key::v);
            player.touch.input.touch_down(1, button.center());
            player.touch.frames(1);
            player.press(Key::v);
            REQUIRE(player.session->insight().view() == View::closed);
            player.touch.input.touch_up(1);
            player.touch.frames(2);
            CHECK(player.table().match().moves() == before);
            CHECK_FALSE(player.table().match().given_up());
            player.tap(button.center());
            player.touch.frames(1);
            CHECK((player.table().match().given_up() || player.table().match().moves() != before));
        }
    }
}

TEST_CASE("giving up ends a hint and your moves, and the board says who won") {
    for (const bool found : {false, true}) {
        CAPTURE(found);
        Player player(desktop, {.seed = 4, .opponent = Opponent::greedy});
        player.play_turn();
        player.press(Key::h);
        REQUIRE(player.session->insight().looking_for_hint());
        if (found)
            for (int frame = 0; !player.session->insight().hint(); ++frame) {
                REQUIRE(frame < 10000);
                player.touch.frames(1);
            }
        player.tap(player.layout.give_up.center());
        player.touch.frames(2);
        REQUIRE(player.table().match().given_up());
        const Insight &insight = player.session->insight();
        CHECK_FALSE(insight.looking_for_hint());
        CHECK_FALSE(insight.hint());
        CHECK_FALSE(insight.open());
        CHECK_FALSE(insight.shown());
        CHECK(status_line(player.table(), insight) == status_line(player.table()));
        CHECK(player.touch.shows("reversi.hud.ladder"));
    }
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy});
    player.play_turn();
    player.press(Key::v);
    player.press(Key::v);
    player.wait_until_shown();
    player.tap(player.layout.give_up.center());
    player.touch.frames(2);
    REQUIRE(player.table().match().given_up());
    CHECK_FALSE(player.session->insight().shown());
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

TEST_CASE("every card of the view is reached in explain mode, on a phone and a desktop" *
          doctest::test_suite("long")) {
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

TEST_CASE("the five buttons stand in rows, large enough for a finger, and their words fit") {
    const auto look = theme();
    for (float width = 320; width <= 2000; width += 24)
        for (float height = 390; height <= 1400; height += 22)
            for (const bool looking : {false, true}) {
                if (width < 844 && height < 568)
                    continue;
                CAPTURE(width);
                CAPTURE(height);
                CAPTURE(looking);
                const Layout layout = layout_for({width, height}, looking);
                const float scale = kinetra::DebugMenu::scale({width, height});
                REQUIRE(layout.hint.top() == layout.look_inside.top());
                REQUIRE(layout.hint.right() < layout.look_inside.left());
                const auto a_finger_hits = [](ui::Rect place) {
                    return place.size.x >= kinetra::min_touch_target &&
                           place.size.y >= kinetra::min_touch_target;
                };
                REQUIRE(a_finger_hits(layout.hint));
                REQUIRE(a_finger_hits(layout.look_inside));
                const auto fits = [&](std::string_view words, ui::Rect place) {
                    return ui::text_width(look, ui::TextRole::body, words) * scale <= place.size.x;
                };
                REQUIRE(fits("HINT", layout.hint));
                for (const View view : {View::closed, View::its_move, View::your_moves})
                    REQUIRE(fits(view_button_text(view), layout.look_inside));
                if (!layout.game_buttons)
                    continue;
                REQUIRE(layout.hint.top() <= layout.new_game.top());
                REQUIRE(layout.new_game.top() <= layout.swap_color.top());
                REQUIRE(layout.swap_color.top() == layout.give_up.top());
                REQUIRE(layout.swap_color.right() < layout.give_up.left());
                for (const ui::Rect place : {layout.new_game, layout.swap_color, layout.give_up})
                    REQUIRE(a_finger_hits(place));
                REQUIRE(fits("NEW GAME", layout.new_game));
                REQUIRE(fits("REMATCH", layout.new_game));
                REQUIRE(fits("PLAY WHITE", layout.swap_color));
                REQUIRE(fits("PLAY BLACK", layout.swap_color));
                REQUIRE(fits("GIVE UP", layout.give_up));
            }
}

TEST_CASE("the panel holds the ladder while nothing is open, and the numbers of a hint or a view instead" *
          doctest::test_suite("long")) {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4, .opponent = Opponent::strategist});
        player.play_turn();
        CHECK(player.touch.shows("reversi.hud.ladder"));
        CHECK_FALSE(player.touch.shows("reversi.insight.choice"));
        player.tap(player.layout.hint.center());
        player.touch.frames(1);
        CHECK_FALSE(player.touch.shows("reversi.hud.ladder"));
        CHECK(player.touch.shows("reversi.insight.choice"));
        player.wait_until_shown();
        CHECK(player.session->insight().shown()->by == hint_giver);
        CHECK(player.session->insight().view() == View::closed);
        CHECK(player.touch.shows("reversi.insight.positions"));
        CHECK(player.touch.shows("reversi.hud.hint"));
        CHECK_FALSE(player.touch.shows("reversi.insight.value"));
        CHECK_FALSE(player.touch.shows("reversi.hud.ladder"));
        player.play_turn();
        CHECK(player.touch.shows("reversi.hud.ladder"));
        CHECK_FALSE(player.touch.shows("reversi.insight.choice"));
        for (const View view : {View::its_move, View::your_moves, View::closed}) {
            player.tap(
                layout_for(viewport, player.session->insight().view() != View::closed).look_inside.center());
            REQUIRE(player.session->insight().view() == view);
            player.touch.frames(1);
            CHECK(player.touch.shows("reversi.hud.ladder") == (view == View::closed));
            CHECK(player.touch.shows("reversi.insight.choice") == (view != View::closed));
        }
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

namespace {
constexpr float slack = 0.01f;

struct Watched {
    Table table;
    Insight insight{};

    void look_at(View view) {
        while (insight.view() != view)
            insight.turn_view();
    }
    void frame() {
        table.advance(step);
        insight.advance(step, table);
    }
    void wait_for_your_turn() {
        int frames = 0;
        do {
            REQUIRE(++frames < 100000);
            frame();
        } while (table.stage() != Stage::choosing && table.stage() != Stage::over);
    }
    void wait_until_shown() {
        for (int frames = 0; !insight.shown(); frame())
            REQUIRE(++frames < 10000);
    }
    bool reach_pass_of(Turn side) {
        for (int frames = 0; frames < 100000 && table.stage() != Stage::over; ++frames) {
            if (table.stage() == Stage::passing && table.match().turn() == side)
                return true;
            if (table.stage() == Stage::choosing)
                table.place(first_choice(table));
            frame();
        }
        return false;
    }
};

struct Drawn {
    ui::Theme look = theme();
    kinetra::Input input = kinetra::SyntheticInput{}.next_frame();
    ui::FrameState state{};
    ui::Frame frame;
    Layout layout;

    explicit Drawn(Vec2 window, bool looking = true)
        : frame(input, look, kinetra::DebugMenu::scale(window), state), layout(layout_for(window, looking)) {}
    std::vector<ui::Rect> places(std::string_view card) const {
        std::vector<ui::Rect> found;
        for (const ui::ExplainEntry &entry : frame.explained().entries())
            if (entry.card == card)
                found.push_back(entry.rect);
        return found;
    }
    Bitboard squares(std::string_view card) const {
        Bitboard found = 0;
        for (const ui::Rect place : places(card)) {
            const auto square = layout.square_at(place.center());
            REQUIRE(square);
            CHECK(place.left() >= layout.square(*square).left() - slack);
            CHECK(place.right() <= layout.square(*square).right() + slack);
            CHECK(place.top() >= layout.square(*square).top() - slack);
            CHECK(place.bottom() <= layout.square(*square).bottom() + slack);
            CHECK_MESSAGE((found & square_bit(*square)) == 0, "two marks on " << square_name(*square));
            found |= square_bit(*square);
        }
        return found;
    }
};

std::string signed_lead(kinetra::GameValue lead) {
    return (lead > 0 ? "+" : "") + std::to_string(lead);
}

std::string panel_card(std::string_view card) {
    if (card == "reversi.insight.choice")
        return "1 move";
    if (card == "reversi.insight.depth" || card == "reversi.insight.endgame" ||
        card == "reversi.insight.positions" || card == "reversi.insight.cut_off" ||
        card == "reversi.insight.seen_before")
        return "2 counts";
    return card == "reversi.insight.line" ? "3 line" : "4 value";
}
}

TEST_CASE("every value MINIMAX 2 shows is your lead in discs after the best answer, in both colors") {
    for (const Side human : {Side::black, Side::white})
        for (const View view : {View::its_move, View::your_moves}) {
            Watched game{Table({.seed = 4, .opponent = Opponent::minimax, .human = human})};
            game.look_at(view);
            game.wait_for_your_turn();
            for (int turn = 0; turn < 6; ++turn) {
                CAPTURE(turn);
                REQUIRE(game.table.place(first_choice(game.table)));
                game.wait_for_your_turn();
                game.wait_until_shown();
                const Seen &seen = *game.insight.shown();
                const auto moves = reversi::testing::moves_of(seen.position);
                REQUIRE(seen.answer.values.size() == moves.size());
                for (std::size_t index = 0; index < moves.size(); ++index) {
                    const auto after = reversi::testing::plain_minimax(Game{}, count_discs,
                                                                       play(seen.position, moves[index]), 1);
                    CHECK(seen.answer.values[index].move == moves[index]);
                    CHECK(value_text(seen.answer, seen.answer.values[index].value, human) ==
                          signed_lead(human == Side::black ? after : -after));
                }
            }
        }
}

TEST_CASE("a hint is refused during a pass and after the end, and a refused hint does not come later") {
    int passes = 0;
    for (std::uint32_t seed = 0; seed < 200 && passes == 0; ++seed) {
        Watched game{Table({.seed = seed, .opponent = Opponent::greedy})};
        for (const Turn side : {Turn::human, Turn::opponent}) {
            if (!game.reach_pass_of(side))
                continue;
            ++passes;
            CHECK_FALSE(game.insight.ask_hint(game.table));
            game.wait_for_your_turn();
            game.frame();
            CHECK_FALSE(game.insight.looking_for_hint());
            CHECK_FALSE(game.insight.hint());
        }
        while (game.table.stage() != Stage::over) {
            if (game.table.stage() == Stage::choosing)
                game.table.place(first_choice(game.table));
            game.frame();
        }
        CHECK_FALSE(game.insight.ask_hint(game.table));
        CHECK_FALSE(game.insight.looking_for_hint());
    }
    CHECK(passes > 0);
}

TEST_CASE("a move in the middle of a search drops it, and the next turn has a search of its own") {
    for (const bool hinted : {false, true}) {
        CAPTURE(hinted);
        Watched game{Table({.seed = 4, .opponent = Opponent::strategist})};
        play_turns(game.table, 4);
        game.look_at(View::your_moves);
        game.frame();
        game.frame();
        if (hinted) {
            REQUIRE(game.insight.ask_hint(game.table));
            game.frame();
        }
        REQUIRE(game.insight.looking());
        REQUIRE(game.table.place(first_choice(game.table)));
        game.frame();
        CHECK_FALSE(game.insight.looking());
        CHECK_FALSE(game.insight.shown());
        CHECK_FALSE(game.insight.looking_for_hint());
        game.wait_for_your_turn();
        CHECK_FALSE(game.insight.shown());
        game.wait_until_shown();
        CHECK(game.insight.shown()->by == Opponent::strategist);
        CHECK(game.insight.shown()->position == game.table.match().position());
        check_same(game.insight.shown()->answer,
                   answer(Opponent::strategist, game.table.match().position(), 0));
    }
}

TEST_CASE("HINT in the middle of the opponent's search takes SOLVER's own frames, and the view follows it" *
          doctest::test_suite("long")) {
    Watched game{Table({.seed = 4, .opponent = Opponent::strategist})};
    play_turns(game.table, 4);
    for (int frames = 0; frames < 30; ++frames)
        game.frame();
    CHECK_FALSE(game.insight.looking());
    game.look_at(View::your_moves);
    game.frame();
    REQUIRE(game.insight.looking());
    REQUIRE(game.insight.ask_hint(game.table));
    CHECK_FALSE(game.insight.shown());
    const Answer searched = answer(Opponent::solver, game.table.match().position(), 0);
    std::uint64_t frames = 0;
    for (; !game.insight.hint(); game.frame())
        REQUIRE(++frames < 10000);
    CHECK(frames == (searched.nodes + nodes_per_frame - 1) / nodes_per_frame);
    CHECK_FALSE(game.insight.looking());
    REQUIRE(game.insight.shown());
    CHECK(game.insight.shown()->by == hint_giver);
    check_same(game.insight.shown()->answer, searched);
}

TEST_CASE("the last move shown is always the newest it made, over games in which either side passes") {
    int between_passes = 0, after_own_pass = 0;
    for (std::uint32_t seed = 0; seed < 40 && (between_passes == 0 || after_own_pass == 0); ++seed) {
        CAPTURE(seed);
        Watched game{Table({.seed = seed, .opponent = Opponent::greedy})};
        game.look_at(View::its_move);
        std::optional<Match> answered;
        while (game.table.stage() != Stage::over) {
            const Match before = game.table.match();
            const Stage stage = game.table.stage();
            if (stage == Stage::choosing)
                REQUIRE(game.table.place(first_choice(game.table)));
            game.frame();
            const auto &moves = game.table.match().moves();
            if (stage == Stage::thinking && moves.size() > before.moves().size()) {
                between_passes += !before.moves().empty() && before.moves().back().is_pass();
                answered = before;
            }
            after_own_pass += stage == Stage::passing && before.turn() == Turn::opponent;
            if (!answered) {
                REQUIRE_FALSE(game.insight.shown());
                continue;
            }
            REQUIRE(game.insight.shown());
            REQUIRE(game.insight.shown()->position == answered->position());
            REQUIRE(game.insight.shown()->answer.move == moves[answered->moves().size()]);
            REQUIRE(game.insight.on_board(game.table) == (moves.size() == answered->moves().size() + 1));
        }
    }
    CHECK(between_passes > 0);
    CHECK(after_own_pass > 0);
}

TEST_CASE("a new game forgets the last move, your moves and the hint, and keeps the view open" *
          doctest::test_suite("long")) {
    for (const int turns : {0, 1}) {
        CAPTURE(turns);
        Watched game{Table({.seed = 4, .opponent = Opponent::minimax})};
        play_turns(game.table, turns);
        game.look_at(View::your_moves);
        game.wait_until_shown();
        REQUIRE(game.insight.ask_hint(game.table));
        game.wait_until_shown();
        REQUIRE(game.insight.hint());
        game.table.new_game();
        game.insight.advance(0, game.table);
        CHECK_FALSE(game.insight.hint());
        CHECK_FALSE(game.insight.shown());
        CHECK(game.insight.view() == View::your_moves);
        game.wait_until_shown();
        CHECK(game.insight.shown()->by == Opponent::minimax);
        CHECK(game.insight.shown()->position == Position{});
        CHECK(game.insight.ask_hint(game.table));
        game.look_at(View::its_move);
        CHECK_FALSE(game.insight.shown());
        CHECK(insight_note(game.table, game.insight) == "MINIMAX 2 has not moved yet.");
    }
}

TEST_CASE("the board marks each move with its value and each empty square of the line with a disc") {
    int passes_in_a_line = 0;
    for (const Side human : {Side::black, Side::white})
        for (const View view : {View::its_move, View::your_moves}) {
            Watched game{Table({.seed = 4, .opponent = Opponent::alpha_beta, .human = human})};
            game.look_at(view);
            game.wait_for_your_turn();
            while (game.table.stage() != Stage::over) {
                CAPTURE(game.table.match().moves().size());
                game.frame();
                Drawn drawn(phone);
                insight_marks(drawn.frame, drawn.layout, game.table, game.insight);
                if (const Seen *seen = game.insight.shown()) {
                    Bitboard valued = 0, line = 0;
                    for (const Move move : reversi::testing::moves_of(seen->position))
                        valued |= square_bit(move.square);
                    for (const Move move : seen->answer.principal_variation) {
                        line |= square_bit(move.square);
                        passes_in_a_line += move.is_pass();
                    }
                    CHECK(drawn.squares("reversi.insight.value") == valued);
                    CHECK(drawn.squares("reversi.insight.line") ==
                          (line & game.table.match().position().empty()));
                }
                CHECK(drawn.places("reversi.hud.hint").empty());
                REQUIRE(game.table.place(first_choice(game.table)));
                game.insight.advance(0, game.table);
                Drawn moved(phone);
                insight_marks(moved.frame, moved.layout, game.table, game.insight);
                CHECK(moved.frame.explained().entries().empty());
                game.wait_for_your_turn();
                if (view == View::your_moves && game.table.stage() == Stage::choosing)
                    game.wait_until_shown();
            }
        }
    CHECK(passes_in_a_line > 0);
}

TEST_CASE("a hint frames its square alone, with the view closed as well, until the next move") {
    Player player(phone, {.seed = 4, .opponent = Opponent::greedy});
    while (disc_count(player.table().match().position().empty()) > 9)
        player.play_turn();
    REQUIRE(player.table().stage() == Stage::choosing);
    player.press(Key::h);
    int frames = 0;
    for (; !player.session->insight().hint(); player.touch.frames(1))
        REQUIRE(++frames < 10000);
    player.touch.frames(1);
    const Square hinted = player.session->insight().hint()->answer.move.square;
    CHECK((player.table().match().choices() & square_bit(hinted)) != 0);
    const auto framed = [&] {
        Bitboard squares = 0;
        for (const ui::ExplainEntry &entry : player.session->explained().entries())
            if (const auto square = player.layout.square_at(entry.rect.center());
                square && entry.card == "reversi.hud.hint")
                squares |= square_bit(*square);
        return squares;
    };
    CHECK(framed() == square_bit(hinted));
    for (int press = 0; press < 3; ++press) {
        player.press(Key::v);
        player.touch.frames(1);
        CHECK(framed() == square_bit(hinted));
    }
    player.tap(player.layout.square(hinted).center());
    player.touch.frames(1);
    CHECK(framed() == 0);
}

TEST_CASE("a game goes on frame for frame the same while you look inside and ask for hints" *
          doctest::test_suite("long")) {
    const auto frames_of_a_game = [](MatchSettings settings, bool looking) {
        Player player(desktop, settings);
        std::vector<std::size_t> played;
        int waited = 0;
        while (player.table().stage() != Stage::over) {
            REQUIRE(played.size() < 100000);
            waited = player.table().stage() == Stage::choosing ? waited + 1 : 0;
            if (looking && played.size() % 7 == 3)
                player.touch.input.tap(Key::v);
            if (looking && waited == 2 && disc_count(player.table().match().position().empty()) <= 7)
                player.touch.input.tap(Key::h);
            if (waited == 5)
                player.touch.input.touch_tap(1, player.layout.square(first_choice(player.table())).center());
            player.touch.frames(1);
            played.push_back(player.table().match().moves().size());
        }
        for (const Move move : player.table().match().moves())
            played.push_back(move.square);
        return played;
    };
    for (const Opponent opponent : {Opponent::random, Opponent::greedy, Opponent::minimax})
        for (const Side human : {Side::black, Side::white}) {
            CAPTURE(card_of(opponent).name);
            const MatchSettings settings{.seed = 11, .opponent = opponent, .human = human};
            CHECK(frames_of_a_game(settings, true) == frames_of_a_game(settings, false));
        }
}

TEST_CASE("the settings panel holds a hint, and no key turns the view behind it" *
          doctest::test_suite("long")) {
    Player player(desktop, {.seed = 4, .opponent = Opponent::strategist});
    player.press(Key::h);
    REQUIRE(player.session->insight().looking_for_hint());
    player.press(Key::control);
    player.press(Key::v);
    player.touch.frames(200);
    CHECK(player.session->insight().looking_for_hint());
    CHECK(player.session->insight().view() == View::closed);
    player.press(Key::control);
    int frames = 0;
    for (; !player.session->insight().hint(); player.touch.frames(1))
        REQUIRE(++frames < 200);
}

TEST_CASE("the end screen takes no key for the view behind it, and the next game takes it again") {
    Player player(phone, {.seed = 1, .opponent = Opponent::random});
    while (player.table().stage() != Stage::over)
        player.play_turn();
    int frames = 0;
    for (; !player.session->end_screen(); player.touch.frames(1))
        REQUIRE(++frames < 1000);
    player.press(Key::v);
    player.press(Key::h);
    CHECK(player.session->insight().view() == View::closed);
    CHECK_FALSE(player.session->insight().looking_for_hint());
    player.press(Key::r);
    REQUIRE(player.table().stage() == Stage::choosing);
    player.press(Key::v);
    player.press(Key::h);
    CHECK(player.session->insight().view() == View::its_move);
    CHECK(player.session->insight().looking_for_hint());
}

TEST_CASE("the words of the view name who looked, what it chose and how the game ends") {
    const auto holds = [](const std::string &text, std::string_view part) {
        return text.find(part) != std::string::npos;
    };
    Watched random{Table({.seed = 4, .opponent = Opponent::random})};
    random.look_at(View::its_move);
    random.frame();
    CHECK(insight_note(random.table, random.insight) == "RANDOM has not moved yet.");
    random.look_at(View::your_moves);
    random.frame();
    CHECK(holds(insight_note(random.table, random.insight), "RANDOM"));
    CHECK(holds(insight_note(random.table, random.insight), "HINT"));
    REQUIRE(random.table.place(first_choice(random.table)));
    random.frame();
    CHECK(holds(insight_note(random.table, random.insight), "your turn"));
    random.wait_for_your_turn();
    random.look_at(View::its_move);
    CHECK(holds(insight_note(random.table, random.insight), "RANDOM"));
    CHECK(holds(insight_note(random.table, random.insight),
                " " + move_name(random.table.match().moves().back()) + " "));

    int won = 0, lost = 0;
    for (const Side human : {Side::black, Side::white})
        for (const std::uint32_t seed : {1u, 2u, 3u, 4u}) {
            Watched game{Table({.seed = seed, .opponent = Opponent::greedy, .human = human})};
            game.wait_for_your_turn();
            while (game.table.stage() == Stage::choosing &&
                   disc_count(game.table.match().position().empty()) > 7) {
                REQUIRE(game.table.place(first_choice(game.table)));
                game.wait_for_your_turn();
            }
            if (game.table.stage() != Stage::choosing)
                continue;
            game.look_at(View::your_moves);
            REQUIRE(game.insight.ask_hint(game.table));
            CHECK(holds(insight_note(game.table, game.insight), "SOLVER"));
            game.wait_until_shown();
            REQUIRE(game.insight.shown()->answer.proven);
            Position end = game.table.match().position();
            while (!finished(end))
                end = play(end, answer(Opponent::solver, end, 0).move);
            const int lead = disc_count(end.of(human)) - disc_count(end.of(opponent(human)));
            const std::string note = insight_note(game.table, game.insight);
            CAPTURE(note);
            CHECK(holds(note, lead == 0  ? "it is a draw."
                              : lead > 0 ? "you win by " + std::to_string(lead) + "."
                                         : "you lose by " + std::to_string(-lead) + "."));
            won += lead > 0;
            lost += lead < 0;
        }
    CHECK(won > 0);
    CHECK(lost > 0);
}

TEST_CASE("the panel shows the move, the counts, the line and the parts in that order, inside its place") {
    std::vector<Watched> games;
    for (const Opponent opponent :
         {Opponent::greedy, Opponent::minimax, Opponent::alpha_beta, Opponent::strategist}) {
        games.push_back({Table({.seed = 4, .opponent = opponent})});
        play_turns(games.back().table, 2);
        games.back().look_at(View::its_move);
        games.back().insight.advance(0, games.back().table);
        REQUIRE(games.back().insight.shown());
    }
    for (const Watched &game : games)
        for (float width = 320; width <= 1920; width += 80)
            for (float height = 568; height <= 1240; height += 48) {
                CAPTURE(width);
                CAPTURE(height);
                Drawn drawn({width, height});
                insight_panel(drawn.frame, drawn.layout.insight, game.table, game.insight);
                std::vector<std::string> order;
                float bottom = drawn.layout.insight.top();
                for (const ui::ExplainEntry &entry : drawn.frame.explained().entries()) {
                    REQUIRE(entry.rect.left() >= drawn.layout.insight.left() - slack);
                    REQUIRE(entry.rect.right() <= drawn.layout.insight.right() + slack);
                    REQUIRE(entry.rect.top() >= drawn.layout.insight.top() - slack);
                    REQUIRE(entry.rect.bottom() <= drawn.layout.insight.bottom() + slack);
                    const std::string part = panel_card(entry.card);
                    if (order.empty() || order.back() != part) {
                        REQUIRE(entry.rect.top() >= bottom - slack);
                        order.push_back(part);
                    }
                    bottom = std::max(bottom, entry.rect.bottom());
                }
                REQUIRE(std::ranges::is_sorted(order));
                REQUIRE(std::ranges::adjacent_find(order) == order.end());
            }
}

TEST_CASE(
    "the bars of an evaluation stand in the panel all together with room for their words, or not at all") {
    Watched game{Table({.seed = 4, .opponent = Opponent::strategist})};
    play_turns(game.table, 1);
    game.look_at(View::its_move);
    game.insight.advance(0, game.table);
    REQUIRE(game.insight.shown());
    int with_bars = 0, without = 0;
    for (float width = 320; width <= 1920; width += 40)
        for (float height = 568; height <= 1240; height += 24) {
            CAPTURE(width);
            CAPTURE(height);
            Drawn drawn({width, height}, false);
            insight_panel(drawn.frame, drawn.layout.insight, game.table, game.insight);
            const std::size_t mobility = drawn.places("reversi.insight.mobility").size();
            REQUIRE(mobility <= 1);
            for (const char *part :
                 {"reversi.board.corner", "reversi.insight.stability", "reversi.insight.parity"})
                REQUIRE(drawn.places(part).size() == mobility);
            const float words = ui::text_height(drawn.look, ui::TextRole::small) * drawn.frame.scale();
            for (const char *part : {"reversi.insight.mobility", "reversi.insight.stability"})
                for (const ui::Rect bar : drawn.places(part))
                    REQUIRE(bar.size.y >= words);
            ++(mobility ? with_bars : without);
        }
    CHECK(with_bars > 0);
    CHECK(without > 0);
}

TEST_CASE("a sentence in the panel is never cut off in the middle") {
    Watched greedy{Table({.seed = 4, .opponent = Opponent::greedy})},
        random{Table({.seed = 4, .opponent = Opponent::random})};
    play_turns(greedy.table, 1);
    greedy.look_at(View::its_move);
    greedy.insight.advance(0, greedy.table);
    REQUIRE(greedy.insight.shown());
    random.look_at(View::your_moves);
    random.frame();
    const auto cut_windows = [](const Watched &game, ui::TextRole role, std::string_view card) {
        int cut = 0;
        for (float width = 320; width <= 1920; width += 40)
            for (float height = 568; height <= 1240; height += 24) {
                Drawn drawn({width, height});
                insight_panel(drawn.frame, drawn.layout.insight, game.table, game.insight);
                const auto lines = ui::wrap_text(drawn.look, role, insight_note(game.table, game.insight),
                                                 drawn.layout.insight.size.x / drawn.frame.scale());
                const std::size_t shown = drawn.places(card).size();
                if (shown != 0 && shown != lines.size() && ++cut == 1)
                    MESSAGE(shown << " of " << lines.size() << " lines at " << width << " x " << height);
            }
        return cut;
    };
    CHECK(cut_windows(random, ui::TextRole::body, "reversi.insight.choice") == 0);
    CHECK(cut_windows(greedy, ui::TextRole::small, "reversi.insight.evaluation") == 0);
}

TEST_CASE("in every window LOOK INSIDE has room to say what was chosen, or why there is nothing to show") {
    Watched game{Table({.seed = 4, .opponent = Opponent::strategist})};
    game.look_at(View::its_move);
    game.frame();
    for (const Vec2 window : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}, Vec2{700, 700}, Vec2{768, 1024},
                              Vec2{960, 950}, Vec2{1000, 900}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        Drawn drawn(window);
        insight_panel(drawn.frame, drawn.layout.insight, game.table, game.insight);
        CHECK_FALSE(drawn.places("reversi.insight.choice").empty());
    }
}

TEST_CASE("every card of the view is reached in explain mode on small phones and a tablet") {
    Watched game{Table({.seed = 4, .opponent = Opponent::strategist})};
    play_turns(game.table, 1);
    game.look_at(View::its_move);
    game.insight.advance(0, game.table);
    REQUIRE(game.insight.shown());
    for (const Vec2 window : {Vec2{360, 640}, Vec2{375, 667}, Vec2{844, 390}, Vec2{768, 1024}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        Drawn drawn(window);
        insight_panel(drawn.frame, drawn.layout.insight, game.table, game.insight);
        for (const char *card :
             {"reversi.insight.choice", "reversi.insight.depth", "reversi.insight.positions",
              "reversi.insight.cut_off", "reversi.insight.seen_before", "reversi.insight.line",
              "reversi.insight.evaluation", "reversi.insight.mobility", "reversi.insight.stability",
              "reversi.insight.parity"})
            CHECK_MESSAGE(!drawn.places(card).empty(), card);
    }
}

TEST_CASE("the open view shows its move, counts, line and bars whole in every window") {
    for (const Opponent opponent : {Opponent::minimax, Opponent::alpha_beta, Opponent::strategist}) {
        Watched game{Table({.seed = 4, .opponent = opponent})};
        play_turns(game.table, 1);
        game.look_at(View::its_move);
        game.insight.advance(0, game.table);
        REQUIRE(game.insight.shown());
        std::vector<Vec2> windows{{360, 640}, {375, 667}, {390, 844}, {320, 568}, {844, 390}, {740, 360},
                                  {640, 360}, {667, 331}, {568, 320}, {640, 480}, {740, 304}};
        for (float width = 320; width <= 1920; width += 40)
            for (float height = 390; height <= 1240; height += 24)
                if (width >= 844 || height >= 568)
                    windows.push_back({width, height});
        for (const Vec2 window : windows) {
            CAPTURE(window.x);
            CAPTURE(window.y);
            Drawn drawn(window);
            insight_panel(drawn.frame, drawn.layout.insight, game.table, game.insight);
            for (const char *card : {"reversi.insight.choice", "reversi.insight.positions",
                                     "reversi.insight.line", "reversi.insight.evaluation"})
                REQUIRE_MESSAGE(!drawn.places(card).empty(), card);
            REQUIRE(drawn.places("reversi.insight.mobility").empty() == (opponent == Opponent::minimax));
            const ui::Rect panel = drawn.layout.insight;
            const auto entries = drawn.frame.explained().entries();
            for (const ui::ExplainEntry &entry : entries) {
                REQUIRE(entry.rect.left() >= panel.left() - slack);
                REQUIRE(entry.rect.top() >= panel.top() - slack);
                REQUIRE(entry.rect.right() <= panel.right() + slack);
                REQUIRE(entry.rect.bottom() <= panel.bottom() + slack);
            }
            const std::size_t bars = opponent == Opponent::minimax ? 1 : 5;
            REQUIRE(entries.size() > bars);
            for (std::size_t bar = entries.size() - bars; bar < entries.size(); ++bar)
                for (std::size_t before = 0; before < bar; ++before)
                    REQUIRE((entries[before].rect.bottom() <= entries[bar].rect.top() + slack ||
                             entries[before].rect.right() <= entries[bar].rect.left() + slack));
        }
    }
}
