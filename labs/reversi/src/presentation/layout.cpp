#include "reversi/presentation/layout.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/gestures.h>

#include <algorithm>
#include <array>
#include <vector>

namespace reversi {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

struct Sizes {
    float margin, gap, score, score_least, status, actions, button_least, panel_least, panel_most,
        ladder_line, ladder;

    explicit Sizes(float scale)
        : margin(pixels(8 * scale)), gap(pixels(6 * scale)), score(pixels(36 * scale)),
          score_least(pixels(144 * scale)), status(pixels(20 * scale)),
          actions(std::max(kinetra::min_touch_target, pixels(30 * scale))), button_least(pixels(74 * scale)),
          panel_least(pixels(200 * scale)), panel_most(pixels(296 * scale)),
          ladder_line(pixels(least_ladder_line * scale + 0.5f)),
          ladder(pixels(static_cast<float>(ladder_lines) * least_ladder_line * scale + 0.5f)) {}
    float scores_side_by_side() const { return 2 * score_least + gap; }
    bool buttons_in_a_row(float width) const { return width >= 3 * button_least + 2 * gap; }
    float buttons(float width) const { return buttons_in_a_row(width) ? actions : 2 * actions + gap; }

  private:
    static float pixels(float length) { return kinetra::overlay::snapped({length, 0}).x; }
};

float whole_squares(float side) {
    return static_cast<float>(board_side * std::max(1, static_cast<int>(side) / board_side));
}

float board_between(ui::Rect area, const Sizes &sizes) {
    constexpr float kept_for_the_whole_ladder = 0.8f;
    const auto board_over = [&](float ladder) {
        return whole_squares(std::min(area.size.x, area.size.y - sizes.score - sizes.status - sizes.actions -
                                                       ladder - 4 * sizes.gap));
    };
    const float over_a_line = board_over(sizes.ladder_line), over_all = board_over(sizes.ladder);
    return over_all >= kept_for_the_whole_ladder * over_a_line ? over_all : over_a_line;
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

void place_buttons(Layout &layout, ui::Rect area, const Sizes &sizes) {
    if (sizes.buttons_in_a_row(area.size.x)) {
        const auto places = ui::columns(area, std::array{ui::fill, ui::fill, ui::fill}, sizes.gap);
        layout.actions = places[0];
        layout.swap_color = places[1];
        layout.give_up = places[2];
        return;
    }
    const auto lines = ui::rows(area, std::array{ui::fill, ui::fill}, sizes.gap);
    const auto places = ui::columns(lines[1], std::array{ui::fill, ui::fill}, sizes.gap);
    layout.actions = lines[0];
    layout.swap_color = places[0];
    layout.give_up = places[1];
}

Layout board_beside_panel(ui::Rect area, const Sizes &sizes, float board) {
    const float room = area.size.x - board - 2 * sizes.gap;
    const float panel = std::clamp(room, 0.f, sizes.panel_most);
    const float left = area.left() + (room - panel) / 2;
    const float top = area.top() + std::max(0.f, area.size.y - board) / 2;
    const bool stacked = panel < sizes.scores_side_by_side();
    const float scores = stacked ? 2 * sizes.score + sizes.gap : sizes.score;
    Layout layout;
    layout.beside = true;
    layout.board = board_at({left, top}, board);
    const auto rows = ui::rows({{layout.board.right() + 2 * sizes.gap, layout.board.top()}, {panel, board}},
                               std::array{scores, sizes.status, ui::fill, sizes.buttons(panel)}, sizes.gap);
    place_scores(layout, rows[0], sizes.gap, stacked);
    layout.status = rows[1];
    layout.insight = rows[2];
    place_buttons(layout, rows[3], sizes);
    return layout;
}

Layout board_between_rows(ui::Rect area, const Sizes &sizes, float board) {
    const float width = std::min(area.size.x, std::max(board, sizes.scores_side_by_side()));
    const ui::Rect column{{area.left() + (area.size.x - width) / 2, area.top()}, {width, area.size.y}};
    const auto rows =
        ui::rows(column, std::array{sizes.score, sizes.status, board, sizes.actions, ui::fill}, sizes.gap);
    Layout layout;
    place_scores(layout, rows[0], sizes.gap, false);
    layout.status = rows[1];
    layout.board = board_at({area.left() + (area.size.x - board) / 2, rows[2].top()}, board);
    place_buttons(layout, rows[3], sizes);
    layout.insight = rows[4];
    return layout;
}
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

Layout layout_for(Vec2 viewport) {
    const Sizes sizes(kinetra::DebugMenu::scale(viewport));
    const float top = kinetra::SettingsOverlay::toolbar_height + sizes.margin;
    const ui::Rect area{
        {sizes.margin, top},
        {std::max(0.f, viewport.x - 2 * sizes.margin), std::max(0.f, viewport.y - top - sizes.margin)}};
    const float beside =
        whole_squares(std::min(area.size.y, area.size.x - sizes.panel_least - 2 * sizes.gap));
    const float between = board_between(area, sizes);
    return beside >= between ? board_beside_panel(area, sizes, beside)
                             : board_between_rows(area, sizes, between);
}
}
