#pragma once

#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

/// Debug-menu rows every Lab application shows. Headless: it uses only Kinetra's plain menu
/// and camera types, so an application's logic layer builds and tests its menu with them.
namespace kinetra_lab {

/// The ZOOM row of a debug menu.
///
/// The camera belongs to the host, and a menu row runs before the frame's camera update, so
/// the row only collects the steps its buttons ask for. Once per frame the application adds
/// take_steps() to the wheel's steps for kinetra::zoom, and calls observe() with the result,
/// which the row then shows. Not copyable, because the row refers to it.
class ZoomControl {
  public:
    ZoomControl() = default;
    ZoomControl(const ZoomControl &) = delete;
    ZoomControl &operator=(const ZoomControl &) = delete;

    /// The row: "ZOOM", the zoom last observed in pixels per world unit, and `[-]` `[+]`
    /// buttons of one zoom step each. At depth 0, below a rule.
    kinetra::DebugEntry entry() {
        return {.label = "ZOOM",
                .value = [this] { return kinetra::debug_number_text(shown_); },
                .decrease = [this] { --steps_; },
                .increase = [this] { ++steps_; },
                .rule_above = true};
    }
    /// The zoom steps the buttons asked for since the last call; positive zooms in.
    float take_steps() { return std::exchange(steps_, 0.f); }
    /// Remembers the camera's zoom for the row to show.
    void observe(const kinetra::Camera2D &camera) { shown_ = camera.pixels_per_unit; }

  private:
    float shown_{}, steps_{};
};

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

/// A check row for a debug layer over `flag`, which the row borrows, with a swatch of the
/// color the layer is drawn in.
inline kinetra::DebugEntry layer_row(std::string label, bool &flag, kinetra::Color color, int depth = 1) {
    auto row = kinetra::debug_check(std::move(label), flag, depth);
    row.swatch = color;
    return row;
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

/// One section of a debug menu: the label of its heading, and what appends its rows.
struct DebugSection {
    std::string label{};
    /// Appends the section's rows; called only while the section is open.
    std::function<void(std::vector<kinetra::DebugEntry> &)> add{};
};

/// Appends the heading of every section of `sections`, in order, and below the heading of
/// the one that is open in `folds` its rows.
inline void add_sections(std::vector<kinetra::DebugEntry> &entries, kinetra::DebugFolds &folds,
                         std::initializer_list<DebugSection> sections) {
    for (const auto &section : sections) {
        entries.push_back(folds.section(section.label));
        if (folds.section_open(section.label))
            section.add(entries);
    }
}

} // namespace kinetra_lab
