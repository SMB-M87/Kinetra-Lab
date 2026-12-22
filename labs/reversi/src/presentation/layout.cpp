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
    float margin, gap, score, status, actions, panel_least, panel_most;

    explicit Sizes(float scale)
        : margin(8 * scale), gap(6 * scale), score(36 * scale), status(20 * scale),
          actions(std::max(kinetra::min_touch_target, 30 * scale)), panel_least(190 * scale),
          panel_most(280 * scale) {}
};

float whole_squares(float side) {
    return static_cast<float>(board_side * std::max(1, static_cast<int>(side) / board_side));
}

ui::Rect board_at(Vec2 corner, float board) {
    return {kinetra::overlay::snapped(corner), {board, board}};
}

void place_scores(Layout &layout, ui::Rect row, float gap) {
    const auto halves = ui::columns(row, std::array{ui::fill, ui::fill}, gap);
    layout.human = halves[0];
    layout.opponent = halves[1];
}

Layout board_beside_panel(ui::Rect area, const Sizes &sizes, float board) {
    const float room = area.size.x - board - 2 * sizes.gap;
    const float panel = std::clamp(room, 0.f, sizes.panel_most);
    const float left = area.left() + (room - panel) / 2;
    const float top = area.top() + std::max(0.f, area.size.y - board) / 2;
    Layout layout;
    layout.beside = true;
    layout.board = board_at({left, top}, board);
    const auto rows = ui::rows({{layout.board.right() + 2 * sizes.gap, layout.board.top()}, {panel, board}},
                               std::array{sizes.score, sizes.status, ui::fill, sizes.actions}, sizes.gap);
    place_scores(layout, rows[0], sizes.gap);
    layout.status = rows[1];
    layout.insight = rows[2];
    layout.actions = rows[3];
    return layout;
}

Layout board_between_rows(ui::Rect area, const Sizes &sizes, float board) {
    const ui::Rect column{{area.left() + (area.size.x - board) / 2, area.top()}, {board, area.size.y}};
    const auto rows =
        ui::rows(column, std::array{sizes.score, sizes.status, board, sizes.actions, ui::fill}, sizes.gap);
    Layout layout;
    place_scores(layout, rows[0], sizes.gap);
    layout.status = rows[1];
    layout.board = board_at(rows[2].corner, board);
    layout.actions = rows[3];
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
    const float beside = std::min(area.size.y, area.size.x - sizes.panel_least - 2 * sizes.gap);
    const float between =
        std::min(area.size.x, area.size.y - sizes.score - sizes.status - sizes.actions - 3 * sizes.gap);
    return beside >= between ? board_beside_panel(area, sizes, whole_squares(beside))
                             : board_between_rows(area, sizes, whole_squares(between));
}
}
