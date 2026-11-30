#pragma once

#include <kinetra/runtime/session.h>
#include <kinetra/view/debug_menu.h>

#include <string>
#include <vector>

namespace kinetra_lab {
/// Height in logical pixels that every Lab session keeps free at the bottom of the window
/// for its statistics lines: the inspector ends above it (kinetra::inspector_area).
inline constexpr float statistics_space = 70;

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
    virtual std::vector<kinetra::DebugRowLabel> debug_rows() { return {}; }
};

} // namespace kinetra_lab
