#include "reversi/presentation/insight_view.h"
#include "reversi/presentation/theme.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace reversi {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::GameValue;
using kinetra::Vec2;

constexpr Color ghost_black{0.10f, 0.19f, 0.18f}, ghost_white{0.62f, 0.73f, 0.69f};
constexpr float ghost_share = 0.40f;

struct Part {
    std::string_view label;
    GameValue Evaluation::*value;
    std::string_view card;
};
constexpr std::array all_parts{
    Part{"MOBILITY", &Evaluation::mobility, "reversi.insight.mobility"},
    Part{"CORNERS", &Evaluation::corners, "reversi.board.corner"},
    Part{"STABILITY", &Evaluation::stability, "reversi.insight.stability"},
    Part{"PARITY", &Evaluation::parity, "reversi.insight.parity"},
    Part{"DISCS", &Evaluation::discs, "reversi.insight.evaluation"},
    Part{"SQUARES", &Evaluation::squares, "reversi.insight.evaluation"},
};

bool weighs(Opponent by, GameValue Evaluation::*part) {
    if (by == Opponent::minimax)
        return part == &Evaluation::discs;
    return part != (by == Opponent::alpha_beta ? &Evaluation::parity : &Evaluation::squares);
}

std::vector<Part> parts_of(Opponent by) {
    std::vector<Part> used;
    for (const Part &part : all_parts)
        if (weighs(by, part.value))
            used.push_back(part);
    return used;
}

std::string name_of(Opponent by) {
    return std::string(card_of(by).name);
}

std::string ending(const Answer &answer, Side you) {
    const GameValue value = value_for(you, answer.value) / final_disc_value;
    if (value == 0)
        return "it is a draw.";
    return value > 0 ? "you win by " + std::to_string(value) + "."
                     : "you lose by " + std::to_string(-value) + ".";
}

float text_height(const ui::Frame &frame, ui::TextRole role) {
    return ui::text_height(frame.theme(), role) * frame.scale();
}

float text_width(const ui::Frame &frame, ui::TextRole role, std::string_view text) {
    return ui::text_width(frame.theme(), role, text) * frame.scale();
}

void write(const ui::Frame &frame, ui::TextRole role, std::string_view text, Vec2 corner, Color color) {
    if (frame.runtime())
        ui::draw_text(*frame.runtime(), frame.theme(), role, text, corner, frame.scale(), color);
}

void write_in_middle(const ui::Frame &frame, ui::TextRole role, std::string_view text, ui::Rect rect,
                     Color color) {
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    const ui::Theme &look = frame.theme();
    const float width = ui::drawn_text_width(*runtime, look, role, text) * frame.scale();
    const float fit = width > rect.size.x ? rect.size.x / width : 1.f;
    const Vec2 size{width * fit, text_height(frame, role) * fit};
    ui::draw_text(*runtime, look, role, text, rect.center() - size / 2, frame.scale() * fit, color);
}

class Column {
  public:
    Column(ui::Rect area, float gap) : area_(area), gap_(gap), top_(area.top()) {}

    float room() const { return area_.bottom() - top_; }
    float gap() const { return gap_; }
    float width() const { return area_.size.x; }
    ui::Rect rest() const { return {{area_.left(), top_}, {area_.size.x, room()}}; }
    std::optional<ui::Rect> take(float height) { return take(height, gap_); }
    std::optional<ui::Rect> take(float height, float gap) {
        if (height > room() + rounding)
            return std::nullopt;
        const ui::Rect row{{area_.left(), top_}, {area_.size.x, height}};
        top_ += height + gap;
        return row;
    }

  private:
    static constexpr float rounding = 0.01f;

    ui::Rect area_;
    float gap_;
    float top_;
};

std::vector<std::string> lines_of(const ui::Frame &frame, float width, ui::TextRole role,
                                  std::string_view text) {
    return ui::wrap_text(frame.theme(), role, text, width / frame.scale());
}

float lines_height(std::size_t lines, float height) {
    return lines == 0 ? 0 : (1.5f * static_cast<float>(lines) - 0.5f) * height;
}

void paragraph(ui::Frame &frame, Column &column, ui::TextRole role, std::string_view text, Color color,
               std::string_view card) {
    const auto lines = lines_of(frame, column.width(), role, text);
    const float height = text_height(frame, role);
    if (lines_height(lines.size(), height) > column.room())
        return;
    for (const std::string &line : lines) {
        const ui::Rect row = *column.take(height, &line == &lines.back() ? column.gap() : height / 2);
        frame.explain(row, card);
        write(frame, role, line, row.corner, color);
    }
}

struct Arrangement {
    float gap{};
    std::size_t bar_columns{1};
    bool counts_on_one_line{};
    float least_width{};
};
constexpr float tight = 3, wide_enough = 400;
constexpr std::array arrangements{
    Arrangement{.gap = 7}, Arrangement{.gap = tight}, Arrangement{.gap = tight, .bar_columns = 2},
    Arrangement{.gap = tight, .bar_columns = 3, .counts_on_one_line = true, .least_width = wide_enough}};

float counts_height(const ui::Frame &frame, const Arrangement &arrangement) {
    const float inset = tight * frame.scale();
    const float value = text_height(frame, ui::TextRole::heading);
    return arrangement.counts_on_one_line ? value + 2 * inset
                                          : value + text_height(frame, ui::TextRole::small) + 3 * inset;
}

std::size_t bar_rows(std::size_t parts, const Arrangement &arrangement) {
    return (parts + arrangement.bar_columns - 1) / arrangement.bar_columns;
}

float height_of(const ui::Frame &frame, const Seen &seen, std::string_view note, float width,
                const Arrangement &arrangement) {
    const float gap = arrangement.gap * frame.scale();
    const float small = text_height(frame, ui::TextRole::small);
    const auto lines = lines_of(frame, width, ui::TextRole::small, note).size();
    float height = text_height(frame, ui::TextRole::heading) + gap + counts_height(frame, arrangement) + gap +
                   text_height(frame, ui::TextRole::body) + gap + lines_height(lines, small);
    if (seen.parts)
        height += static_cast<float>(bar_rows(parts_of(seen.by).size(), arrangement)) *
                  (gap + text_height(frame, ui::TextRole::body));
    return height;
}

const Arrangement *fitting(const ui::Frame &frame, const Seen &seen, std::string_view note, ui::Rect area) {
    for (const Arrangement &arrangement : arrangements)
        if (area.size.x >= arrangement.least_width * frame.scale() &&
            height_of(frame, seen, note, area.size.x, arrangement) <= area.size.y)
            return &arrangement;
    return nullptr;
}

void counts(ui::Frame &frame, Column &column, const Seen &seen, const Arrangement &arrangement) {
    const auto row = column.take(counts_height(frame, arrangement));
    if (!row)
        return;
    const std::array<InsightCount, 4> cells = insight_counts(seen);
    const ui::Theme &look = frame.theme();
    const float value = text_height(frame, ui::TextRole::heading);
    const float label = text_height(frame, ui::TextRole::small);
    const float inset = tight * frame.scale();
    const auto places = ui::columns(*row, std::array{ui::fill, ui::fill, ui::fill, ui::fill}, inset);
    for (std::size_t index = 0; index < cells.size(); ++index) {
        const InsightCount &cell = cells[index];
        const ui::Rect place = places[index];
        frame.explain(place, cell.card);
        if (frame.runtime())
            ui::draw_frame(*frame.runtime(), place, ui::control_frame(look, false), frame.scale());
        const ui::Rect inside = ui::inset(place, inset);
        const auto halves = arrangement.counts_on_one_line
                                ? ui::columns(inside, std::array{ui::fill, ui::fill}, inset)
                                : ui::rows(inside, std::array{value, label}, inset);
        write_in_middle(frame, ui::TextRole::heading, cell.value, halves[0], look.colors.value);
        write_in_middle(frame, ui::TextRole::small, cell.label, halves[1], look.colors.dim);
    }
}

void line(ui::Frame &frame, Column &column, const Seen &seen) {
    const auto row = column.take(text_height(frame, ui::TextRole::body));
    if (!row)
        return;
    frame.explain(*row, "reversi.insight.line");
    const float more = text_width(frame, ui::TextRole::body, " ...");
    std::string text = "LINE";
    std::size_t number = 0;
    for (const Move move : seen.answer.principal_variation) {
        const std::string next = "  " + std::to_string(++number) + " " + move_name(move);
        const bool last = number == seen.answer.principal_variation.size();
        if (text_width(frame, ui::TextRole::body, text + next) + (last ? 0 : more) > row->size.x) {
            text += " ...";
            break;
        }
        text += next;
    }
    write(frame, ui::TextRole::body, text, row->corner, frame.theme().colors.text);
}

void part_bar(ui::Frame &frame, ui::Rect row, const Part &part, GameValue value, GameValue longest) {
    frame.explain(row, part.card);
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    const ui::Theme &look = frame.theme();
    const auto places = ui::columns(row,
                                    std::array{text_width(frame, ui::TextRole::small, "STABILITY "), ui::fill,
                                               text_width(frame, ui::TextRole::small, "-8888")},
                                    look.metrics.gap * frame.scale());
    const float text_top = row.center().y - text_height(frame, ui::TextRole::small) / 2;
    write(frame, ui::TextRole::small, part.label, {places[0].left(), text_top}, look.colors.text);
    const ui::Rect track = places[1];
    ui::draw_frame(*runtime, track, {.fill = look.colors.section}, frame.scale());
    if (longest > 0) {
        const float reach = static_cast<float>(value) / static_cast<float>(longest) * track.size.x / 2;
        const float left = track.center().x + std::min(0.f, reach);
        ui::draw_frame(*runtime,
                       {{left, track.top() + 1}, {std::max(reach, -reach), std::max(0.f, track.size.y - 2)}},
                       {.fill = value < 0 ? board_color::newest : look.colors.accent}, frame.scale());
    }
    ui::draw_frame(*runtime, {{track.center().x, track.top()}, {1, track.size.y}}, {.fill = look.colors.dim},
                   frame.scale());
    const std::string text = value_text(value);
    const float width = ui::drawn_text_width(*runtime, look, ui::TextRole::small, text) * frame.scale();
    write(frame, ui::TextRole::small, text, {row.right() - width, text_top}, look.colors.bright);
}

void part_bars(ui::Frame &frame, const Column &column, const Seen &seen, Side you, std::size_t bar_columns) {
    const std::vector<Part> parts = parts_of(seen.by);
    const std::size_t row_count = (parts.size() + bar_columns - 1) / bar_columns;
    const auto rows = static_cast<float>(row_count);
    const float height = std::min(2 * text_height(frame, ui::TextRole::body),
                                  (column.room() - (rows - 1) * column.gap()) / rows);
    GameValue longest = 0;
    for (const Part &part : parts)
        longest = std::max({longest, *seen.parts.*part.value, -(*seen.parts.*part.value)});
    const std::vector<ui::Rect> bands =
        ui::rows(column.rest(), std::vector<float>(row_count, height), column.gap());
    const std::vector<float> widths(bar_columns, ui::fill);
    for (std::size_t index = 0; index < parts.size(); ++index) {
        const std::vector<ui::Rect> places = ui::columns(bands[index / bar_columns], widths,
                                                         2 * frame.theme().metrics.padding * frame.scale());
        part_bar(frame, places[index % bar_columns], parts[index],
                 value_for(you, *seen.parts.*parts[index].value), longest);
    }
}

void ghost_disc(ui::Frame &frame, ui::Rect square, Side side, std::size_t number, bool tagged) {
    frame.explain(square, "reversi.insight.line");
    if (!frame.runtime())
        return;
    const float radius = ghost_share * square.size.x;
    const ui::Rect disc = ui::inset(square, square.size.x / 2 - radius);
    const bool black = side == Side::black;
    ui::draw_frame(*frame.runtime(), disc,
                   {.fill = black ? ghost_black : ghost_white,
                    .border = board_color::choice,
                    .border_width = square.size.x / 40 + 0.5f,
                    .radius = radius},
                   1);
    write_in_middle(frame, ui::TextRole::heading, std::to_string(number),
                    {disc.corner + Vec2{radius / 3, tagged ? 0.1f * radius : radius / 3},
                     Vec2{radius, radius} * (4.f / 3)},
                    black ? board_color::white : board_color::black);
}

bool has_value(const Answer &answer, Move move) {
    return std::ranges::any_of(answer.values, [move](const auto &scored) { return scored.move == move; });
}

void value_tag(ui::Frame &frame, ui::Rect square, const std::string &text, bool chosen) {
    const float inset = square.size.x / 45 + 1;
    const float height = text_height(frame, ui::TextRole::small) + 3 * inset;
    const ui::Rect tag{{square.left() + inset, square.bottom() - inset - height},
                       {square.size.x - 2 * inset, height}};
    frame.explain(tag, "reversi.insight.value");
    if (!frame.runtime())
        return;
    const ui::Theme &look = frame.theme();
    ui::draw_frame(*frame.runtime(), tag,
                   {.fill = chosen ? look.colors.accent : look.colors.surface,
                    .radius = look.metrics.corner_radius * frame.scale()},
                   1);
    write_in_middle(frame, ui::TextRole::small, text, ui::inset(tag, inset),
                    chosen ? board_color::black : look.colors.bright);
}

void hint_mark(ui::Frame &frame, ui::Rect square) {
    frame.explain(square, "reversi.hud.hint");
    if (frame.runtime())
        ui::draw_frame(*frame.runtime(), ui::inset(square, square.size.x / 30),
                       {.fill = {0, 0, 0, 0},
                        .border = frame.theme().colors.warning,
                        .border_width = square.size.x / 20 + 1},
                       1);
}
}

std::string_view view_button_text(View view) {
    switch (view) {
    case View::closed:
        return "LOOK INSIDE";
    case View::its_move:
        return "YOUR MOVES";
    case View::your_moves:
        return "CLOSE VIEW";
    }
    return {};
}

std::string insight_heading(const Seen &seen, View view, Side you) {
    const std::string move = move_name(seen.answer.move);
    const std::string value =
        (ends_game(seen.answer.value) ? "you " : "") + value_text(seen.answer, seen.answer.value, you);
    return view == View::its_move ? name_of(seen.by) + " chose " + move + ": " + value
                                  : name_of(seen.by) + " for you: " + move + ", " + value;
}

std::array<InsightCount, 4> insight_counts(const Seen &seen) {
    const Answer &answer = seen.answer;
    return {{{grouped_digits(answer.depth), "DEPTH",
              seen.by == Opponent::solver ? "reversi.insight.endgame" : "reversi.insight.depth"},
             {grouped_digits(answer.nodes), "POSITIONS", "reversi.insight.positions"},
             {grouped_digits(answer.cut_branches), "CUT OFF", "reversi.insight.cut_off"},
             {grouped_digits(answer.table_hits), "SEEN BEFORE", "reversi.insight.seen_before"}}};
}

std::string insight_note(const Table &table, const Insight &insight) {
    const Match &match = table.match();
    const Side you = match.settings().human;
    const Opponent opponent = match.settings().opponent;
    const Seen *seen = insight.shown();
    const bool its = insight.view() == View::its_move;
    if (!seen) {
        if (its)
            return name_of(opponent) + " has not moved yet.";
        if (table.stage() != Stage::choosing)
            return "Your moves appear here when it is your turn.";
        if (insight.looking_for_hint())
            return name_of(hint_giver) + " is looking at your moves.";
        if (opponent == Opponent::random)
            return name_of(opponent) + " looks at nothing. Press HINT to see your moves as " +
                   name_of(hint_giver) + " sees them.";
        return name_of(opponent) + " is looking at your moves.";
    }
    const Answer &answer = seen->answer;
    if (seen->by == Opponent::random)
        return name_of(opponent) + " looks at nothing: it chose " + move_name(answer.move) + " by chance.";
    if (answer.proven)
        return "Searched to the end: with the best play of both, " + ending(answer, you);
    if (ends_game(answer.value))
        return "The line ends the game: " + ending(answer, you);
    if (seen->by == Opponent::greedy)
        return "The value is your lead in discs right after the move.";
    if (seen->by == Opponent::minimax)
        return "The value is your lead in discs at the end of the line.";
    if (!seen->parts)
        return "Plus is good for you.";
    return "What the value is made of, at the end of the line. Plus is good for you.";
}

void insight_marks(ui::Frame &frame, const Layout &layout, const Table &table, const Insight &insight) {
    if (insight.hint())
        hint_mark(frame, layout.square(insight.hint()->answer.move.square));
    const Seen *seen = insight.shown();
    if (seen && insight.on_board(table)) {
        const Bitboard empty = table.match().position().empty();
        Position position = seen->position;
        std::size_t number = 0;
        for (const Move move : seen->answer.principal_variation) {
            ++number;
            if ((empty & square_bit(move.square)) != 0)
                ghost_disc(frame, layout.square(move.square), position.to_move, number,
                           has_value(seen->answer, move));
            position = play(position, move);
        }
        for (const auto &[move, value] : seen->answer.values)
            if (!move.is_pass())
                value_tag(frame, layout.square(move.square),
                          value_text(seen->answer, value, table.match().settings().human),
                          move == seen->answer.move);
    }
}

void insight_panel(ui::Frame &frame, ui::Rect area, const Table &table, const Insight &insight) {
    if (insight.view() == View::closed)
        return;
    const ui::Theme &look = frame.theme();
    const Side you = table.match().settings().human;
    const Seen *seen = insight.shown();
    const std::string note = insight_note(table, insight);
    if (!seen || seen->by == Opponent::random) {
        Column column(area, look.metrics.padding * frame.scale());
        paragraph(frame, column, ui::TextRole::body, note, look.colors.text, "reversi.insight.choice");
        return;
    }
    const Arrangement *whole = fitting(frame, *seen, note, area);
    const Arrangement &arrangement = whole ? *whole : arrangements[1];
    Column column(area, arrangement.gap * frame.scale());
    if (const auto row = column.take(text_height(frame, ui::TextRole::heading))) {
        frame.explain(*row, "reversi.insight.choice");
        write(frame, ui::TextRole::heading, insight_heading(*seen, insight.view(), you), row->corner,
              look.colors.bright);
    }
    counts(frame, column, *seen, arrangement);
    line(frame, column, *seen);
    if (!whole && seen->parts)
        return;
    paragraph(frame, column, ui::TextRole::small, note, look.colors.dim, "reversi.insight.evaluation");
    if (whole && seen->parts)
        part_bars(frame, column, *seen, you, arrangement.bar_columns);
}
}
