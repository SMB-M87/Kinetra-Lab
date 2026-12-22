#include "reversi/presentation/screen.h"
#include "reversi/presentation/insight_view.h"
#include "reversi/presentation/theme.h"

#include <kinetra/runtime/effects.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

namespace reversi {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Vec2;

constexpr float disc_share = 0.40f, choice_share = 0.19f, newest_share = 0.11f;
constexpr Bitboard corner_squares = square_bit(square_at(0, 0)) | square_bit(square_at(board_side - 1, 0)) |
                                    square_bit(square_at(0, board_side - 1)) |
                                    square_bit(square_at(board_side - 1, board_side - 1));
constexpr float marked_share = 0.46f, glow_share = 0.44f, disc_thickness = 0.14f;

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

void draw_ellipse(kinetra::Runtime &runtime, Vec2 center, Vec2 radii, Color color) {
    runtime.renderer().ellipse(runtime.camera.screen_to_world(center), radii / runtime.camera.pixels_per_unit,
                               0, color);
}

void draw_turning_disc(kinetra::Runtime &runtime, Vec2 center, float radius, Side side, float open) {
    if (open >= 1) {
        draw_disc(runtime, center, radius, side);
        return;
    }
    const float across = std::max(open, disc_thickness) * radius;
    const float rim = radius / 14 + 1;
    draw_ellipse(runtime, center, {across, radius}, board_color::rim);
    draw_ellipse(runtime, center, {std::max(across - rim, 0.f), radius - rim},
                 side == Side::black ? board_color::black : board_color::white);
}

void draw_choice(kinetra::Runtime &runtime, Vec2 center, float radius, Color inside) {
    draw_circle(runtime, center, radius, board_color::choice);
    draw_circle(runtime, center, radius * 0.72f, inside);
}

void draw_glow(kinetra::Runtime &runtime, Vec2 center, float cell, float strength) {
    Color color = board_color::newest;
    color.a = strength;
    const float reach = disc_share * cell;
    ui::draw_frame(runtime, {center - Vec2{reach, reach}, Vec2{reach, reach} * 2.f},
                   {.fill = {0, 0, 0, 0}, .radius = reach, .shadow = color, .shadow_blur = glow_share * cell},
                   1);
}

float score_disc_radius(ui::Rect plate) {
    return plate.size.y / 4;
}

Vec2 score_disc(const ui::Frame &frame, ui::Rect plate) {
    return {plate.left() + frame.theme().metrics.padding * frame.scale() + score_disc_radius(plate),
            plate.center().y};
}

void draw_board(ui::Frame &frame, kinetra::Runtime &runtime, const Layout &layout, const Table &table,
                const Effects &effects, std::optional<Square> pointed) {
    const Match &match = table.match();
    const Bitboard choices = table.stage() == Stage::choosing ? match.choices() : 0;
    const Bitboard discs = ~match.position().empty();
    const kinetra::ui::Motion &motion = frame.theme().motion;
    const float cell = layout.square(0).size.x;
    const float line = cell / 90 + 0.5f;
    ui::draw_frame(runtime, ui::inset(layout.board, -2), {.fill = board_color::line}, 1);
    for (Square square = 0; square < square_count; ++square) {
        const ui::Rect place = layout.square(square);
        const bool choice = (choices & square_bit(square)) != 0;
        const Color floor = choice && pointed == square ? board_color::lit_square : board_color::square;
        ui::draw_frame(runtime, ui::inset(place, line), {.fill = floor}, 1);
        if (choice)
            draw_choice(runtime, place.center(), choice_share * cell * effects.ring_scale(square), floor);
    }
    const Square newest = match.newest();
    if (newest != Move::no_square)
        draw_glow(runtime, layout.square(newest).center(), cell, effects.glow(motion));
    kinetra::draw_particles(runtime.renderer(), effects.sparks());
    for (Square square = 0; square < square_count; ++square) {
        if ((discs & square_bit(square)) == 0)
            continue;
        const Vec2 center = layout.square(square).center();
        const DiscPose pose = effects.disc(square, table, motion);
        if (pose.flight)
            continue;
        if (pose.marked)
            draw_circle(runtime, center, marked_share * cell, board_color::newest);
        draw_turning_disc(runtime, center, disc_share * cell * pose.swell, pose.side, pose.open);
        if (newest == square)
            draw_circle(runtime, center, newest_share * cell, board_color::newest);
    }
    for (Square square = 0; square < square_count; ++square)
        if ((discs & square_bit(square)) != 0)
            if (const DiscPose pose = effects.disc(square, table, motion); pose.flight && *pose.flight > 0) {
                const ui::Rect plate = pose.side == match.settings().human ? layout.human : layout.opponent;
                draw_disc(
                    runtime,
                    kinetra::lerp(score_disc(frame, plate), layout.square(square).center(), *pose.flight),
                    disc_share * cell * *pose.flight, pose.side);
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
        else if ((corner_squares & square_bit(square)) != 0)
            frame.explain(layout.square(square), "reversi.board.corner");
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
    const float radius = score_disc_radius(rect);
    const float middle = rect.center().y;
    draw_disc(*runtime, score_disc(frame, rect), radius, side);
    const auto text = [&](ui::TextRole role, std::string_view words, float left, Color color) {
        ui::draw_text(*runtime, look, role, words, {left, middle - ui::text_height(look, role) * scale / 2},
                      scale, color);
    };
    text(role_of_name, name, rect.left() + 2 * inset + 2 * radius, look.colors.bright);
    const std::string discs = count_text(disc_count(position.of(side)));
    const float width = ui::drawn_text_width(*runtime, look, ui::TextRole::title, discs) * scale;
    text(ui::TextRole::title, discs, rect.right() - inset - width, look.colors.bright);
}

void status(ui::Frame &frame, ui::Rect rect, const Table &table, const Insight &insight) {
    frame.explain(rect, "reversi.hud.turn");
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    const ui::Theme &look = frame.theme();
    const float height = ui::text_height(look, ui::TextRole::heading) * frame.scale();
    const bool told = table.stage() == Stage::passing || table.stage() == Stage::over;
    ui::draw_text(*runtime, look, ui::TextRole::heading, status_line(table, insight),
                  {rect.left(), rect.center().y - height / 2}, frame.scale(),
                  told ? look.colors.warning : look.colors.bright);
}

std::string_view opponent_name(const Match &match) {
    return card_of(match.settings().opponent).name;
}

std::string result_line(const Match &match) {
    if (match.given_up())
        return "You gave up, " + std::string(opponent_name(match)) + " wins";
    const Side human = match.settings().human;
    const int own = disc_count(match.position().of(human));
    const int other = disc_count(match.position().of(opponent(human)));
    const auto end = match.result();
    if (end == Result::drawn)
        return "A draw, " + count_text(own) + " to " + count_text(other);
    if (end == Result::won)
        return "You win, " + count_text(own) + " to " + count_text(other);
    return std::string(opponent_name(match)) + " wins, " + count_text(other) + " to " + count_text(own);
}

bool button_when(ui::Frame &frame, ui::Rect rect, std::string_view label, std::string_view card,
                 bool usable) {
    if (usable)
        return ui::button(frame, rect, label, card);
    frame.explain(rect, card);
    if (kinetra::Runtime *runtime = frame.runtime()) {
        const ui::Theme &look = frame.theme();
        const float scale = frame.scale();
        const Vec2 words{ui::drawn_text_width(*runtime, look, ui::TextRole::body, label) * scale,
                         ui::text_height(look, ui::TextRole::body) * scale};
        ui::draw_frame(*runtime, rect, ui::control_frame(look, false), scale);
        ui::draw_text(*runtime, look, ui::TextRole::body, label, rect.center() - words / 2, scale,
                      look.colors.dim);
    }
    return false;
}

struct LadderRow {
    ui::Rect place{};
    float mark{}, name{};
    std::array<float, 3> counts{};
};

LadderRow ladder_row(ui::Rect place, float padding, float count) {
    const float mark = place.size.y / 4;
    LadderRow row{.place = place, .mark = mark, .name = place.left() + 2 * padding + 2 * mark};
    for (std::size_t column = 0; column < row.counts.size(); ++column)
        row.counts.at(column) =
            place.right() - padding - static_cast<float>(row.counts.size() - 1 - column) * count;
    return row;
}

void ladder_words(ui::Frame &frame, const LadderRow &row, std::string_view name,
                  const std::array<std::string, 3> &counts, Color color) {
    kinetra::Runtime &runtime = *frame.runtime();
    const ui::Theme &look = frame.theme();
    const float scale = frame.scale();
    const float top = row.place.center().y - ui::text_height(look, ui::TextRole::small) * scale / 2;
    ui::draw_text(runtime, look, ui::TextRole::small, name, {row.name, top}, scale, color);
    for (std::size_t column = 0; column < counts.size(); ++column) {
        const auto &count = counts.at(column);
        const float width = ui::drawn_text_width(runtime, look, ui::TextRole::small, count) * scale;
        ui::draw_text(runtime, look, ui::TextRole::small, count, {row.counts.at(column) - width, top}, scale,
                      color);
    }
}

void draw_ladder(ui::Frame &frame, ui::Rect area, const Ladder &ladder, std::optional<Opponent> playing) {
    const ui::Theme &look = frame.theme();
    const float scale = frame.scale(), padding = look.metrics.padding * scale;
    const std::size_t shown = ladder_lines_in(area, scale);
    if (shown == 0 || (shown == 1 && !playing))
        return;
    const auto lines = static_cast<float>(shown);
    const float line = shown == 1 ? least_ladder_line * scale : std::min(area.size.y / lines, 14 * scale);
    const ui::Rect panel{area.corner, {area.size.x, std::min(area.size.y, line * lines)}};
    frame.explain(panel, "reversi.hud.ladder");
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    ui::draw_frame(*runtime, panel, ui::panel_frame(look), scale);
    const bool folded = shown == folded_ladder_lines;
    const float longest = ui::text_width(look, ui::TextRole::small, "DRAWN") * scale;
    const auto rungs = ui::columns(panel, std::vector<float>(folded ? 2 : 1, ui::fill));
    const auto place = [&](std::size_t index) {
        const std::size_t under = shown - 1;
        const std::size_t column = index > under ? 1 : 0;
        const ui::Rect side = rungs[column];
        const float width = side.size.x;
        return ladder_row(
            {{side.left(), panel.top() + static_cast<float>(index - column * under) * line}, {width, line}},
            padding, folded ? 0.12f * width : std::max(0.17f * width, longest + padding));
    };
    const auto rung = [&](std::size_t index, Opponent opponent) {
        const LadderRow row = place(index);
        const Tally &tally = ladder.tally(opponent);
        const bool current = playing == opponent;
        if (current)
            ui::draw_frame(*runtime, row.place, ui::control_frame(look, true), scale);
        const Vec2 mark{row.place.left() + padding + row.mark, row.place.center().y};
        draw_circle(*runtime, mark, row.mark, ladder.beaten(opponent) ? look.colors.on : look.colors.dim);
        if (!ladder.beaten(opponent))
            draw_circle(*runtime, mark, row.mark * 0.7f, look.colors.surface);
        ladder_words(frame, row, card_of(opponent).name,
                     {count_text(tally.won), count_text(tally.drawn), count_text(tally.lost)},
                     current ? look.colors.bright : look.colors.text);
    };
    if (shown == 1) {
        rung(0, *playing);
        return;
    }
    const std::string beaten =
        "BEATEN " + std::to_string(ladder.beaten_count()) + " OF " + std::to_string(opponent_count);
    LadderRow heading = ladder_row({panel.corner, {panel.size.x, line}}, padding,
                                   std::max(0.17f * panel.size.x, longest + padding));
    heading.name = panel.left() + padding;
    if (folded)
        ladder_words(frame, heading, beaten, {"", "", "WON, DRAWN, LOST"}, look.colors.dim);
    else
        ladder_words(frame, heading, beaten, {"WON", "DRAWN", "LOST"}, look.colors.dim);
    for (std::size_t index = 0; index < opponent_count; ++index)
        rung(index + 1, static_cast<Opponent>(opponent_count - 1 - index));
}
}

void ladder_table(ui::Frame &frame, ui::Rect area, const Ladder &ladder, std::optional<Opponent> lit) {
    draw_ladder(frame, area, ladder, lit);
}

void still_board(ui::Frame &frame, ui::Rect area, const Position &position, Square newest) {
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    const Layout layout{.board = area};
    const float cell = layout.square(0).size.x, line = cell / 90 + 0.5f;
    ui::draw_frame(*runtime, ui::inset(area, -2), {.fill = board_color::line}, 1);
    for (Square square = 0; square < square_count; ++square) {
        const ui::Rect place = layout.square(square);
        ui::draw_frame(*runtime, ui::inset(place, line), {.fill = board_color::square}, 1);
        for (const Side side : {Side::black, Side::white})
            if ((position.of(side) & square_bit(square)) != 0)
                draw_disc(*runtime, place.center(), disc_share * cell, side);
        if (newest == square)
            draw_circle(*runtime, place.center(), newest_share * cell, board_color::newest);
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

std::string status_line(const Table &table, const Insight &insight) {
    const std::string giver(card_of(hint_giver).name);
    if (insight.looking_for_hint())
        return giver + " looks for your move";
    if (insight.hint())
        return giver + " would play " + move_name(insight.hint()->answer.move);
    return status_line(table);
}

ScreenPress play_screen(ui::Frame &frame, const Layout &layout, const Table &table, const Effects &effects,
                        const Ladder &ladder, const Insight &insight, bool live) {
    const auto point = kinetra::ui_actions(frame.input()).point;
    const auto pointed = live ? layout.square_at(point.position) : std::nullopt;
    if (kinetra::Runtime *runtime = frame.runtime())
        draw_board(frame, *runtime, layout, table, effects, pointed);
    explain_board(frame, layout, table);
    insight_marks(frame, layout, table, insight);
    const Match &match = table.match();
    const Side human = match.settings().human;
    const ui::TextRole names = name_role(frame, layout.opponent, opponent_name(match));
    score(frame, layout.human, table, human, "YOU", names);
    score(frame, layout.opponent, table, opponent(human), opponent_name(match), names);
    status(frame, layout.status, table, insight);
    if (insight.open())
        insight_panel(frame, layout.insight, table, insight);
    else
        draw_ladder(frame, layout.insight, ladder, match.settings().opponent);
    ScreenPress press;
    press.hint = ui::button(frame, layout.hint, "HINT", "reversi.hud.hint") && live;
    press.turn_view =
        ui::button(frame, layout.look_inside, view_button_text(insight.view()), "reversi.hud.look_inside") &&
        live;
    if (layout.take_back.size.x > 0)
        press.take_back = button_when(frame, layout.take_back, "TAKE BACK", "reversi.hud.take_back",
                                      table.can_take_back()) &&
                          live;
    if (layout.game_buttons) {
        press.new_game =
            ui::button(frame, layout.new_game, table.stage() == Stage::over ? "REMATCH" : "NEW GAME",
                       "reversi.hud.new_game") &&
            live;
        press.swap_color =
            ui::button(frame, layout.swap_color, human == Side::black ? "PLAY WHITE" : "PLAY BLACK",
                       "reversi.hud.swap_color") &&
            live;
        press.give_up =
            button_when(frame, layout.give_up, "GIVE UP", "reversi.hud.give_up", match.under_way()) && live;
    }
    press.pointed = pointed;
    if (point.started)
        press.square = pointed;
    return press;
}
}
