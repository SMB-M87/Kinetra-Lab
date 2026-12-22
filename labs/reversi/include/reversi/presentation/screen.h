#pragma once

#include "reversi/board.h"
#include "reversi/ladder.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/table.h"

#include <kinetra/runtime/ui/frame.h>

#include <optional>
#include <string>

namespace reversi {
struct ScreenPress {
    std::optional<Square> square{};
    bool new_game{};
    bool swap_color{};
    bool give_up{};
};

std::string status_line(const Table &table);
std::string tally_line(const Tally &tally);

ScreenPress play_screen(kinetra::ui::Frame &frame, const Layout &layout, const Table &table,
                        const Ladder &ladder, bool live);
}
