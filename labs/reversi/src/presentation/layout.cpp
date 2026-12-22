#include "reversi/presentation/layout.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/gestures.h>

#include <algorithm>
#include <array>
#include <numeric>
#include <vector>

namespace reversi {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

struct Sizes {
    float margin, gap, score, score_least, status, actions, button_least, panel_least, panel_most;
    float ladder_line, ladder_folded, ladder;
    float looking_wide, looking_beside, looking_high, looking_low;

    explicit Sizes(float scale)
        : margin(pixels(8 * scale)), gap(pixels(6 * scale)), score(pixels(36 * scale)),
          score_least(pixels(144 * scale)), status(pixels(20 * scale)),
          actions(std::max(kinetra::min_touch_target, pixels(30 * scale))), button_least(pixels(74 * scale)),
          panel_least(pixels(200 * scale)), panel_most(pixels(296 * scale)), ladder_line(for_lines(1, scale)),
          ladder_folded(for_lines(folded_ladder_lines, scale)), ladder(for_lines(ladder_lines, scale)),
          looking_wide(pixels(400 * scale)), looking_beside(pixels(100 * scale)),
          looking_high(pixels(90 * scale)), looking_low(pixels(64 * scale)) {}
    float looking(float width) const { return width >= looking_wide ? looking_low : looking_high; }
    float scores_side_by_side() const { return 2 * score_least + gap; }
    float in_a_row(int buttons) const {
        return static_cast<float>(buttons) * button_least + static_cast<float>(buttons - 1) * gap;
    }
    int button_lines(float width) const { return width >= in_a_row(5) ? 1 : width >= in_a_row(3) ? 2 : 3; }
    float buttons(float width) const {
        const auto lines = static_cast<float>(button_lines(width));
        return lines * actions + (lines - 1) * gap;
    }

  private:
    static float for_lines(std::size_t lines, float scale) {
        return pixels(static_cast<float>(lines) * least_ladder_line * scale + 0.5f);
    }
    static float pixels(float length) { return kinetra::overlay::snapped({length, 0}).x; }
};

float whole_squares(float side) {
    return static_cast<float>(board_side * std::max(1, static_cast<int>(side) / board_side));
}

template <class BoardOver>
float board_over_ladder(const Sizes &sizes, bool two_rows_of_buttons, const BoardOver &board_over) {
    constexpr float kept_for_the_whole_ladder = 0.8f, kept_for_the_folded_ladder = 0.9f;
    const float over_a_line = board_over(sizes.ladder_line), over_all = board_over(sizes.ladder);
    if (!two_rows_of_buttons)
        return over_all >= kept_for_the_whole_ladder * over_a_line ? over_all : over_a_line;
    if (over_all == over_a_line)
        return over_all;
    const float over_folded =
        board_over(std::max(sizes.ladder_folded, sizes.looking_high - sizes.actions - sizes.gap));
    return over_folded >= kept_for_the_folded_ladder * over_a_line ? over_folded : over_a_line;
}

ui::Rect board_at(Vec2 corner, float board) {
    return {kinetra::overlay::snapped(corner), {board, board}};
}

void place_scores(Layout &layout, ui::Rect area, float gap, bool stacked) {
    constexpr std::array halves{ui::fill, ui::fill};
    const auto places = stacked ? ui::rows(area, halves, gap) : ui::columns(area, halves, gap);
    layout.human = places[0];
    layout.opponent = places[1];
}

void place_looks(Layout &layout, ui::Rect area, const Sizes &sizes) {
    const bool three = area.size.x >= sizes.in_a_row(3);
    const auto places = ui::columns(area, std::vector<float>(three ? 3 : 2, ui::fill), sizes.gap);
    layout.hint = places[0];
    layout.look_inside = places[1];
    if (three)
        layout.take_back = places[2];
}

void place_buttons(Layout &layout, ui::Rect area, const Sizes &sizes) {
    const int lines = sizes.button_lines(area.size.x);
    if (lines == 1) {
        constexpr std::array words{44.f, 70.f, 60.f, 58.f, 68.f, 52.f};
        const float share = (area.size.x - static_cast<float>(words.size() - 1) * sizes.gap) /
                            std::accumulate(words.begin(), words.end(), 0.f);
        std::vector<float> widths(words.size(), ui::fill);
        std::transform(words.begin(), words.end() - 1, widths.begin(),
                       [share](float word) { return word * share; });
        const auto places = ui::columns(area, widths, sizes.gap);
        layout.hint = places[0];
        layout.look_inside = places[1];
        layout.take_back = places[2];
        layout.new_game = places[3];
        layout.swap_color = places[4];
        layout.give_up = places[5];
        return;
    }
    const std::vector<float> heights(static_cast<std::size_t>(lines), ui::fill);
    const auto rows = ui::rows(area, heights, sizes.gap);
    constexpr std::array halves{ui::fill, ui::fill};
    place_looks(layout, rows[0], sizes);
    if (lines == 2) {
        const auto places = ui::columns(rows[1], std::array{ui::fill, ui::fill, ui::fill}, sizes.gap);
        layout.new_game = places[0];
        layout.swap_color = places[1];
        layout.give_up = places[2];
        return;
    }
    const auto middle = ui::columns(rows[1], halves, sizes.gap);
    const auto last = ui::columns(rows[2], halves, sizes.gap);
    layout.take_back = middle[0];
    layout.new_game = middle[1];
    layout.swap_color = last[0];
    layout.give_up = last[1];
}

Layout board_beside_panel(ui::Rect area, const Sizes &sizes, float board, bool looking) {
    const float beside_panel = area.right() - sizes.panel_least - 2 * sizes.gap - board;
    const float left = std::max(area.left(), std::min(area.center().x - board / 2, beside_panel));
    const float panel = std::clamp(area.right() - left - board - 2 * sizes.gap, 0.f, sizes.panel_most);
    const float top = area.top() + std::max(0.f, area.size.y - board) / 2;
    const bool stacked = panel < sizes.scores_side_by_side();
    const float scores = stacked ? 2 * sizes.score + sizes.gap : sizes.score;
    Layout layout;
    layout.beside = true;
    layout.board = board_at({left, top}, board);
    const float buttons = sizes.buttons(panel);
    const bool low = board - scores - sizes.status - buttons - 3 * sizes.gap < sizes.looking_beside &&
                     buttons > sizes.actions;
    layout.game_buttons = !(low && looking);
    const float under_status = low ? (looking ? sizes.actions : buttons) : ui::fill;
    const auto rows =
        ui::rows({{layout.board.right() + 2 * sizes.gap, layout.board.top()}, {panel, board}},
                 std::array{scores, sizes.status, under_status, low ? ui::fill : buttons}, sizes.gap);
    place_scores(layout, rows[0], sizes.gap, stacked);
    layout.status = rows[1];
    layout.insight = rows[low ? 3 : 2];
    if (layout.game_buttons)
        place_buttons(layout, rows[low ? 2 : 3], sizes);
    else
        place_looks(layout, rows[2], sizes);
    return layout;
}

ui::Rect across(ui::Rect row, ui::Rect column) {
    return {{column.left(), row.top()}, {column.size.x, row.size.y}};
}

ui::Rect middle_of(ui::Rect area, float width) {
    return {{area.left() + (area.size.x - width) / 2, area.top()}, {width, area.size.y}};
}

Layout board_between_rows(ui::Rect area, const Sizes &sizes, float board, bool looking, bool game_buttons) {
    const float width = std::min(area.size.x, std::max(board, sizes.scores_side_by_side()));
    const ui::Rect buttons =
        middle_of(area, area.size.x >= sizes.in_a_row(5) ? std::max(width, sizes.in_a_row(5)) : width);
    const float above = sizes.score + sizes.status + 2 * sizes.gap;
    const float below = sizes.buttons(buttons.size.x) + sizes.looking_high + 2 * sizes.gap;
    const float down =
        std::max(0.f, std::min(area.size.y - below - board, (area.size.y - board) / 2) - above);
    const ui::Rect column = middle_of({area.corner + Vec2{0, down}, area.size - Vec2{0, down}}, width);
    const auto rows =
        ui::rows(column,
                 std::array{sizes.score, sizes.status, board,
                            game_buttons ? sizes.buttons(buttons.size.x) : sizes.actions, ui::fill},
                 sizes.gap);
    Layout layout;
    place_scores(layout, rows[0], sizes.gap, false);
    layout.status = rows[1];
    layout.board = board_at({area.left() + (area.size.x - board) / 2, rows[2].top()}, board);
    layout.game_buttons = game_buttons;
    if (game_buttons)
        place_buttons(layout, across(rows[3], buttons), sizes);
    else
        place_looks(layout, rows[3], sizes);
    layout.insight = looking ? across(rows[4], area) : rows[4];
    return layout;
}
}

std::size_t ladder_lines_in(ui::Rect area, float scale) {
    const float line = least_ladder_line * scale;
    if (area.size.y >= static_cast<float>(ladder_lines) * line)
        return ladder_lines;
    if (area.size.y >= static_cast<float>(folded_ladder_lines) * line &&
        area.size.x >= folded_ladder_width * scale)
        return folded_ladder_lines;
    return area.size.y >= line ? 1 : 0;
}

ui::Rect Layout::square(Square square) const {
    const Vec2 size = board.size / static_cast<float>(board_side);
    const int column = square % board_side, row = square / board_side;
    return {board.corner + Vec2{static_cast<float>(column) * size.x, static_cast<float>(row) * size.y}, size};
}

std::optional<Square> Layout::square_at(Vec2 point) const {
    for (Square candidate = 0; candidate < square_count; ++candidate)
        if (square(candidate).contains(point))
            return candidate;
    return std::nullopt;
}

Layout layout_for(Vec2 viewport, bool looking) {
    const Sizes sizes(kinetra::DebugMenu::scale(viewport));
    const float top = kinetra::SettingsOverlay::toolbar_height + sizes.margin;
    const ui::Rect area{
        {sizes.margin, top},
        {std::max(0.f, viewport.x - 2 * sizes.margin), std::max(0.f, viewport.y - top - sizes.margin)}};
    const auto over = [&](float buttons, float panel) {
        return whole_squares(std::min(area.size.x, area.size.y - sizes.score - sizes.status - buttons -
                                                       panel - 4 * sizes.gap));
    };
    const float buttons = sizes.buttons(area.size.x);
    const float beside =
        whole_squares(std::min(area.size.y, area.size.x - sizes.panel_least - 2 * sizes.gap));
    const float closed = board_over_ladder(sizes, sizes.button_lines(area.size.x) > 1,
                                           [&](float ladder) { return over(buttons, ladder); });
    const float every_button = looking ? over(buttons, sizes.looking(area.size.x)) : closed;
    const float between =
        looking ? std::min(closed, std::max(every_button, over(sizes.actions, sizes.looking(area.size.x))))
                : closed;
    return beside >= closed ? board_beside_panel(area, sizes, beside, looking)
                            : board_between_rows(area, sizes, between, looking, every_button >= between);
}
}
