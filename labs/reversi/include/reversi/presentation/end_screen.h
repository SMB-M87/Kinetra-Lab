#pragma once

#include "reversi/ladder.h"
#include "reversi/match.h"
#include "reversi/replay.h"

#include <kinetra/runtime/ui/end_screen.h>

#include <string_view>

namespace reversi {
inline constexpr std::string_view end_screen_card = "reversi.hud.end_screen";

inline constexpr std::string_view end_chart_card = "reversi.hud.end_chart";

enum class Kept { saved, for_now, without_moves };

kinetra::ui::EndScreen end_screen_of(const Match &match, const Tally &tally = {}, Kept kept = Kept::saved);

kinetra::ui::EndRow games_button_row(const kinetra::ui::Frame &frame);
struct EndExtras {
    kinetra::ui::Rect chart{};
    kinetra::ui::Rect games{};
};
EndExtras end_extras(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                     const kinetra::ui::EndScreen &screen);
bool end_extras_frame(kinetra::ui::Frame &frame, const EndExtras &places, const Replay &replay,
                      const MatchSettings &settings, const kinetra::ui::EndScreenState &state);
}
