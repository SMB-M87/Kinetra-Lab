#pragma once

#include "reversi/board.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/layout.h>

#include <optional>

namespace reversi {
struct Layout {
    kinetra::ui::Rect board{};
    kinetra::ui::Rect human{}, opponent{};
    kinetra::ui::Rect status{};
    kinetra::ui::Rect insight{};
    kinetra::ui::Rect hint{}, look_inside{};
    kinetra::ui::Rect new_game{}, swap_color{}, give_up{};
    bool beside{};
    bool game_buttons{true};

    kinetra::ui::Rect square(Square square) const;
    std::optional<Square> square_at(kinetra::Vec2 point) const;
};

Layout layout_for(kinetra::Vec2 viewport, bool looking = false);
}
