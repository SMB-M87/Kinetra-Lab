#pragma once

#include <kinetra/runtime/debug_view.h>
#include <kinetra/runtime/session.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/debug_menu.h>

#include <chrono>
#include <concepts>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace kinetra_lab {
/// A row of a session's debug menu as a tool sees it: its text and its nesting level.
struct DebugRow {
    std::string label;
    int depth{};
};

/// The label and depth of every entry of `entries`, in order: what a session returns from
/// Session::debug_rows().
inline std::vector<DebugRow> debug_rows_of(std::span<const kinetra::DebugEntry> entries) {
    std::vector<DebugRow> rows;
    rows.reserve(entries.size());
    for (const auto &entry : entries)
        rows.push_back({entry.label, entry.depth});
    return rows;
}

/// The rows of a session's debug menu for one frame's update: `rows()` while `menu` shows,
/// and none while it is hidden, when it takes no click and draws nothing. The rows are built
/// again on the frame after the shortcut shows the menu.
template <std::invocable Rows>
std::vector<kinetra::DebugEntry> rows_while_shown(const kinetra::DebugMenu &menu, Rows &&rows) {
    return menu.visible ? std::forward<Rows>(rows)() : std::vector<kinetra::DebugEntry>{};
}

/// Runs `advance`, the ticks of one frame, and records in `budget` the ticks it returns and
/// the wall-clock time it took, which decides how many ticks the next frame may run
/// (kinetra::TickBudget::ticks). Returns the ticks. The clock is the session's: no simulation
/// decision reads it.
template <std::invocable Advance> std::uint64_t timed_ticks(kinetra::TickBudget &budget, Advance &&advance) {
    const auto started = std::chrono::steady_clock::now();
    const std::uint64_t ran = std::forward<Advance>(advance)();
    budget.record(ran, std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
    return ran;
}

/// Base of every Lab session. Lab applications leave through their settings panel (the
/// application's SCENARIOS, DIFFICULTY or BLUEPRINTS, or EXIT), the LAUNCHER button of the
/// page that leads to, or the window's close button, never through Escape, which their
/// screens use themselves.
class Session : public kinetra::Session {
  public:
    bool close_on_escape() const override { return false; }
    /// One-line summary of the session's state (pause, counters, last action) for tests
    /// and diagnostics. The window title shows only the application's name, so this text
    /// is never on screen.
    virtual std::string status() = 0;
    /// The rows of the session's debug menu as they stand, top to bottom, whether the menu
    /// shows or not; empty when the session has none at the moment. For tools and tests
    /// that click a row by its label instead of its number. The rows change with every
    /// click that opens a section or a list, so ask again after one.
    virtual std::vector<DebugRow> debug_rows() { return {}; }
};

} // namespace kinetra_lab
