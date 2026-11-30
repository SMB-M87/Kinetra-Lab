#pragma once

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/zoom_control.h>

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

/// The labels and limits of the debug-menu rows every Lab application shows. Headless: it
/// uses only Kinetra's plain menu types, so an application's logic layer builds and tests
/// its menu with them. The row mechanisms are Kinetra's (view/debug_menu.h, view/zoom_control.h).
namespace kinetra_lab {

/// The ZOOM row of every Lab application's debug menu, over `zoom`, which the row borrows:
/// at depth 0, below a rule (kinetra::ZoomControl::entry).
inline kinetra::DebugEntry zoom_entry(kinetra::ZoomControl &zoom) {
    auto row = zoom.entry("ZOOM");
    row.rule_above = true;
    return row;
}

/// Slowest and fastest UPS of every Lab application's UPS row, in ticks per wall-clock
/// second. A million is far above what the simulations reach; the rate the clock achieves
/// then falls behind the setting, and the statistics show by how much.
inline constexpr std::uint64_t slowest_ups = 1, fastest_ups = 1000000;

/// Share of a frame's interval (kinetra::FrameRateSetting::interval) that a frame's ticks may
/// use, for kinetra::TickBudget: the rest is for drawing and the window system, so the frame
/// rate holds when the UPS asks for more than the processor can do.
inline constexpr double tick_share = 0.75;

/// The UPS row of a debug menu over `ups`, which the row borrows: it shows the ticks per
/// second, its buttons halve and double them, and a typed number sets them, within
/// [slowest_ups, fastest_ups] (kinetra::debug_rate).
inline kinetra::DebugEntry ups_entry(std::uint64_t &ups, int depth = 1) {
    return kinetra::debug_rate(
        "UPS", [&ups] { return ups; }, [&ups](std::uint64_t value) { ups = value; }, slowest_ups, fastest_ups,
        depth);
}

/// What the RUNNING and SINGLE TICK rows do in one application. Pausing differs per
/// application (a request for the next frame, a flag, a call on the simulation), so the rows
/// only fix what the user sees. The functions are borrowed like a kinetra::DebugEntry's.
struct RunControls {
    /// Whether the simulation advances on its own.
    std::function<bool()> running{};
    /// A click on RUNNING: pauses a running simulation and resumes a paused one.
    std::function<void()> toggle{};
    /// A click on SINGLE TICK: advances one tick and leaves the simulation paused.
    std::function<void()> single_tick{};
};

/// Appends the first two rows of every Lab application's SIMULATION section: RUNNING, a check
/// that is on while `controls.running()`, and SINGLE TICK, a command; both at depth 1.
inline void add_run_rows(std::vector<kinetra::DebugEntry> &entries, RunControls controls) {
    entries.push_back({.label = "RUNNING",
                       .action = std::move(controls.toggle),
                       .kind = kinetra::DebugEntryKind::check,
                       .active = std::move(controls.running),
                       .depth = 1});
    entries.push_back({.label = "SINGLE TICK", .action = std::move(controls.single_tick), .depth = 1});
}

} // namespace kinetra_lab
