#pragma once

#include "reversi/ladder.h"
#include "reversi/match.h"

#include <kinetra/runtime/ui/end_screen.h>

#include <string_view>

namespace reversi {
inline constexpr std::string_view end_screen_card = "reversi.hud.end_screen";

enum class Kept { saved, for_now };

kinetra::ui::EndScreen end_screen_of(const Match &match, const Tally &tally = {}, Kept kept = Kept::saved);
}
