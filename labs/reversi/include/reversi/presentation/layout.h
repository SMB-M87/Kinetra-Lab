#pragma once

#include "reversi/board.h"
#include "reversi/opponents.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <optional>

namespace reversi {
inline constexpr std::size_t ladder_lines = opponent_count + 1;
inline constexpr std::size_t folded_ladder_lines = opponent_count / 2 + 1;
inline constexpr float least_ladder_line = 12, folded_ladder_width = 280;

struct Layout {
    kinetra::ui::Rect board{};
    kinetra::ui::Rect human{}, opponent{};
    kinetra::ui::Rect status{};
    kinetra::ui::Rect insight{};
    kinetra::ui::Rect hint{}, look_inside{}, take_back{};
    kinetra::ui::Rect new_game{}, swap_color{}, give_up{};
    bool beside{};
    bool game_buttons{true};

    kinetra::ui::Rect square(Square square) const;
    std::optional<Square> square_at(kinetra::Vec2 point) const;
    friend constexpr bool operator==(const Layout &, const Layout &) = default;
};

std::size_t ladder_lines_in(kinetra::ui::Rect area, float scale);
Layout layout_for(kinetra::Vec2 viewport, bool looking = false);
}
