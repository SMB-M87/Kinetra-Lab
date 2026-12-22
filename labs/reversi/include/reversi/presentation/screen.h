#pragma once

#include "reversi/board.h"
#include "reversi/ladder.h"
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
    bool swap_color{};
    bool give_up{};
};

std::string status_line(const Table &table);

void ladder_table(kinetra::ui::Frame &frame, kinetra::ui::Rect area, const Ladder &ladder,
                  std::optional<Opponent> lit);
void still_board(kinetra::ui::Frame &frame, kinetra::ui::Rect area, const Position &position, Square newest);

ScreenPress play_screen(kinetra::ui::Frame &frame, const Layout &layout, const Table &table,
                        const Effects &effects, const Ladder &ladder, bool live);
}
