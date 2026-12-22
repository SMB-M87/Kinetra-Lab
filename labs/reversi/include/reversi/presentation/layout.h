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
    kinetra::ui::Rect actions{};
    kinetra::ui::Rect new_game{}, hint{}, look_inside{};
    bool beside{};

    kinetra::ui::Rect square(Square square) const;
    std::optional<Square> square_at(kinetra::Vec2 point) const;
};

Layout layout_for(kinetra::Vec2 viewport, bool looking = false);
}
