#pragma once

#include "reversi/board.h"
#include "reversi/presentation/effects.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/table.h"

#include <kinetra/runtime/ui/frame.h>

#include <optional>
#include <string>

namespace reversi {
struct ScreenPress {
    std::optional<Square> square{};
    std::optional<Square> pointed{};
    bool new_game{};
};

std::string status_line(const Table &table);

ScreenPress play_screen(kinetra::ui::Frame &frame, const Layout &layout, const Table &table,
                        const Effects &effects, bool live);
}
