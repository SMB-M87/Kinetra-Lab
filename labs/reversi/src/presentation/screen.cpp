#include "reversi/presentation/screen.h"
#include "reversi/presentation/theme.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>

#include <string_view>

namespace reversi {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Vec2;

constexpr float disc_share = 0.40f, choice_share = 0.19f, newest_share = 0.11f;

std::string count_text(int discs) {
    return std::to_string(discs);
}

void draw_circle(kinetra::Runtime &runtime, Vec2 center, float radius, Color color) {
    runtime.renderer().circle(runtime.camera.screen_to_world(center), radius / runtime.camera.pixels_per_unit,
                              color);
}

void draw_disc(kinetra::Runtime &runtime, Vec2 center, float radius, Side side) {
    const float rim = radius / 14 + 1;
    draw_circle(runtime, center, radius, board_color::rim);
    draw_circle(runtime, center, radius - rim, side == Side::black ? board_color::black : board_color::white);
}

void draw_choice(kinetra::Runtime &runtime, Vec2 center, float radius, Color inside) {
    draw_circle(runtime, center, radius, board_color::choice);
    draw_circle(runtime, center, radius * 0.72f, inside);
}

void draw_board(kinetra::Runtime &runtime, const Layout &layout, const Table &table,
                std::optional<Square> pointed) {
    const Match &match = table.match();
    const Position &position = match.position();
    const Bitboard choices = table.stage() == Stage::choosing ? match.choices() : 0;
    const float cell = layout.square(0).size.x;
    const float line = cell / 90 + 0.5f;
    ui::draw_frame(runtime, ui::inset(layout.board, -2), {.fill = board_color::line}, 1);
    for (Square square = 0; square < square_count; ++square) {
        const ui::Rect place = layout.square(square);
        const Bitboard bit = square_bit(square);
        const bool lit = pointed == square && (choices & bit) != 0;
        const Color floor = lit ? board_color::lit_square : board_color::square;
        ui::draw_frame(runtime, ui::inset(place, line), {.fill = floor}, 1);
        for (const Side side : {Side::black, Side::white})
            if ((position.of(side) & bit) != 0)
                draw_disc(runtime, place.center(), disc_share * cell, side);
        if ((choices & bit) != 0)
            draw_choice(runtime, place.center(), choice_share * cell, floor);
        if (match.newest() == square)
            draw_circle(runtime, place.center(), newest_share * cell, board_color::newest);
    }
}

void explain_board(ui::Frame &frame, const Layout &layout, const Table &table) {
    const Match &match = table.match();
    const Bitboard discs = ~match.position().empty();
    const Bitboard choices = table.stage() == Stage::choosing ? match.choices() : 0;
    frame.explain(layout.board, "reversi.board.squares");
    for (Square square = 0; square < square_count; ++square)
        if ((discs & square_bit(square)) != 0)
            frame.explain(layout.square(square),
                          match.newest() == square ? "reversi.board.newest_disc" : "reversi.board.disc");
        else if ((choices & square_bit(square)) != 0)
            frame.explain(layout.square(square), "reversi.board.legal_move");
}

ui::TextRole name_role(ui::Frame &frame, ui::Rect score, std::string_view longest) {
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return ui::TextRole::body;
    const ui::Theme &look = frame.theme();
    const float words = ui::drawn_text_width(*runtime, look, ui::TextRole::body, longest) +
                        ui::drawn_text_width(*runtime, look, ui::TextRole::title, "64");
    const float needed = score.size.y / 2 + (4 * look.metrics.padding + words) * frame.scale();
    return needed <= score.size.x ? ui::TextRole::body : ui::TextRole::small;
}

void score(ui::Frame &frame, ui::Rect rect, const Table &table, Side side, std::string_view name,
           ui::TextRole role_of_name) {
    frame.explain(rect, "reversi.hud.score");
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    const ui::Theme &look = frame.theme();
    const float scale = frame.scale();
    const Position &position = table.match().position();
    const bool to_move = table.stage() != Stage::over && position.to_move == side;
    ui::draw_frame(*runtime, rect, ui::control_frame(look, to_move), scale);
    const float inset = look.metrics.padding * scale;
    const float radius = rect.size.y / 4;
    const float middle = rect.center().y;
    draw_disc(*runtime, {rect.left() + inset + radius, middle}, radius, side);
    const auto text = [&](ui::TextRole role, std::string_view words, float left, Color color) {
        ui::draw_text(*runtime, look, role, words, {left, middle - ui::text_height(look, role) * scale / 2},
                      scale, color);
    };
    text(role_of_name, name, rect.left() + 2 * inset + 2 * radius, look.colors.bright);
    const std::string discs = count_text(disc_count(position.of(side)));
    const float width = ui::drawn_text_width(*runtime, look, ui::TextRole::title, discs) * scale;
    text(ui::TextRole::title, discs, rect.right() - inset - width, look.colors.bright);
}

void status(ui::Frame &frame, ui::Rect rect, const Table &table) {
    frame.explain(rect, "reversi.hud.turn");
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    const ui::Theme &look = frame.theme();
    const float height = ui::text_height(look, ui::TextRole::heading) * frame.scale();
    const bool told = table.stage() == Stage::passing || table.stage() == Stage::over;
    ui::draw_text(*runtime, look, ui::TextRole::heading, status_line(table),
                  {rect.left(), rect.center().y - height / 2}, frame.scale(),
                  told ? look.colors.warning : look.colors.bright);
}

std::string_view opponent_name(const Match &match) {
    return card_of(match.settings().opponent).name;
}

std::string result_line(const Match &match) {
    const Side human = match.settings().human;
    const int own = disc_count(match.position().of(human));
    const int other = disc_count(match.position().of(opponent(human)));
    if (own == other)
        return "A draw, " + count_text(own) + " to " + count_text(other);
    if (own > other)
        return "You win, " + count_text(own) + " to " + count_text(other);
    return std::string(opponent_name(match)) + " wins, " + count_text(other) + " to " + count_text(own);
}
}

std::string status_line(const Table &table) {
    const Match &match = table.match();
    const std::string name(opponent_name(match));
    switch (table.stage()) {
    case Stage::choosing: {
        const int moves = disc_count(match.choices());
        return "Your turn: " + count_text(moves) + (moves == 1 ? " move" : " moves");
    }
    case Stage::thinking:
        return name + " is thinking";
    case Stage::passing:
        return match.turn() == Turn::human ? "You have no move: you pass" : name + " has no move: it passes";
    case Stage::over:
        return result_line(match);
    }
    return {};
}

ScreenPress play_screen(ui::Frame &frame, const Layout &layout, const Table &table, bool live) {
    const auto point = kinetra::ui_actions(frame.input()).point;
    const auto pointed = live ? layout.square_at(point.position) : std::nullopt;
    if (kinetra::Runtime *runtime = frame.runtime())
        draw_board(*runtime, layout, table, pointed);
    explain_board(frame, layout, table);
    const Match &match = table.match();
    const Side human = match.settings().human;
    const ui::TextRole names = name_role(frame, layout.opponent, opponent_name(match));
    score(frame, layout.human, table, human, "YOU", names);
    score(frame, layout.opponent, table, opponent(human), opponent_name(match), names);
    status(frame, layout.status, table);
    const bool new_game = ui::button(frame, layout.actions, "NEW GAME", "reversi.hud.new_game");
    ScreenPress press;
    press.new_game = live && new_game;
    if (point.started)
        press.square = pointed;
    return press;
}
}
