#pragma once

#include "reversi/presentation/insight.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/table.h"

#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <string>
#include <string_view>

namespace reversi {
struct InsightCount {
    std::string value;
    std::string_view label;
    std::string_view card;
};

std::string_view view_button_text(View view);
std::string insight_heading(const Seen &seen, View view, Side you);
std::array<InsightCount, 4> insight_counts(const Seen &seen);
std::string insight_note(const Table &table, const Insight &insight);

void insight_marks(kinetra::ui::Frame &frame, const Layout &layout, const Table &table,
                   const Insight &insight);
void insight_panel(kinetra::ui::Frame &frame, kinetra::ui::Rect area, const Table &table,
                   const Insight &insight);
}
