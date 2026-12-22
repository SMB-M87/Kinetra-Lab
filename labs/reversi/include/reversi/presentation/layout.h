#pragma once

#include "reversi/board.h"
#include "reversi/opponents.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <optional>

namespace reversi {
inline constexpr std::size_t ladder_lines = opponent_count + 1;
inline constexpr float least_ladder_line = 12;

struct Layout {
    kinetra::ui::Rect board{};
    kinetra::ui::Rect human{}, opponent{};
    kinetra::ui::Rect status{};
    kinetra::ui::Rect insight{};
    kinetra::ui::Rect actions{}, swap_color{}, give_up{};
    bool beside{};

    kinetra::ui::Rect square(Square square) const;
    std::optional<Square> square_at(kinetra::Vec2 point) const;
};

Layout layout_for(kinetra::Vec2 viewport);
}
