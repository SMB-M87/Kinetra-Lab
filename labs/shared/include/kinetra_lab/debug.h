#pragma once

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/zoom_control.h>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// The labels and limits of the debug-menu rows every Lab application shows. Headless: it
/// uses only Kinetra's plain menu types, so an application's logic layer builds and tests
/// its menu with them. The row mechanisms are Kinetra's (view/debug_menu.h, view/zoom_control.h).
namespace kinetra_lab {

/// A row's label and the id of its explain card (`<lab>.<kind>.<name>`).
struct RowCard {
    std::string_view label, card;
};

/// Gives every row from `first` on that has no card yet the card of its label in `cards`. The
/// rows of the shared helpers (this header, kinetra::add_layer_rows) carry no card of their
/// own, and a label is unique only within its section, so each section names its own.
inline void name_cards(std::vector<kinetra::DebugEntry> &entries, std::size_t first,
                       std::span<const RowCard> cards) {
    for (auto row = entries.begin() + static_cast<std::ptrdiff_t>(first); row != entries.end(); ++row)
        for (const auto &named : cards)
            if (row->card.empty() && row->label == named.label)
                row->card = named.card;
}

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

/// What the RUNNING and SINGLE TICK rows do in an application that does not yet hold its time
/// in a kinetra::TimeControl: the rows only fix what the user sees. The functions are borrowed
/// like a kinetra::DebugEntry's. A lab with a TimeControl uses the overload of add_run_rows()
/// over it, so its rows, keys and toolbar buttons share one state (SMB-M87/Kinetra-Lab#728).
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

/// The rows of add_run_rows() over the lab's `time`, which the rows borrow: RUNNING is on while
/// `time` is not paused and toggles its pause; SINGLE TICK queues one tick
/// (kinetra::TimeControl::request_step()), which pauses. A click acts on `time` at once; the
/// lab's next frame runs it. The UPS row stays the base rate that `time`'s speed is a factor on.
inline void add_run_rows(std::vector<kinetra::DebugEntry> &entries, kinetra::TimeControl &time) {
    add_run_rows(entries, {.running = [&time] { return !time.paused(); },
                           .toggle = [&time] { time.toggle_pause(); },
                           .single_tick = [&time] { time.request_step(); }});
}

/// The heading of the debug-menu section whose rows switch the systems of an application's
/// tick pipeline (kinetra::Pipeline) off and on again: a debug function, never a setting.
inline constexpr std::string_view systems_section = "SYSTEMS";

/// One system of an application's tick pipeline, as its SYSTEMS section and its summaries
/// name it.
struct SystemSwitch {
    /// The row text and the name in the `systems off` line, in capitals.
    std::string_view label;
    /// The system's index in the pipeline.
    std::size_t index{};
    /// Whether the section has a row for it. False for a system a setting already switches
    /// (Dotio's PASSING): the setting stays its switch. Such a system is still named in the
    /// `systems off` line should anything switch it off.
    bool row{true};
};

/// A kinetra::Pipeline, or anything with its run-time switches.
template <class P>
concept SwitchablePipeline = requires(P &pipeline, const P &read, std::size_t index) {
    { read.enabled(index) } -> std::convertible_to<bool>;
    pipeline.enable(index);
    pipeline.disable(index);
};

/// Appends a check row at depth 1 per entry of `systems` that has a row, in the given order
/// (the tick's): on while the system runs, and a click switches it off or on. The rows borrow
/// `pipeline`. A row for an index outside the pipeline throws std::out_of_range when it is
/// read or clicked, as kinetra::Pipeline does.
template <SwitchablePipeline Pipeline>
void add_system_rows(std::vector<kinetra::DebugEntry> &entries, Pipeline &pipeline,
                     std::span<const SystemSwitch> systems) {
    for (const auto &system : systems) {
        if (!system.row)
            continue;
        entries.push_back({.label = std::string(system.label),
                           .action =
                               [&pipeline, index = system.index] {
                                   if (pipeline.enabled(index))
                                       pipeline.disable(index);
                                   else
                                       pipeline.enable(index);
                               },
                           .kind = kinetra::DebugEntryKind::check,
                           .active = [&pipeline, index = system.index] { return pipeline.enabled(index); },
                           .depth = 1});
    }
}

/// The labels of the entries of `systems` whose system is off in `pipeline`, in the given
/// order; empty while every one runs.
template <SwitchablePipeline Pipeline>
std::vector<std::string_view> systems_off(const Pipeline &pipeline, std::span<const SystemSwitch> systems) {
    std::vector<std::string_view> off;
    for (const auto &system : systems)
        if (!pipeline.enabled(system.index))
            off.push_back(system.label);
    return off;
}

/// Switches every system of `systems` on again in `pipeline`, those without a row included:
/// what RESET PARAMETERS does to the SYSTEMS rows, so a reset run names no system off.
template <SwitchablePipeline Pipeline>
void enable_systems(Pipeline &pipeline, std::span<const SystemSwitch> systems) {
    for (const auto &system : systems)
        pipeline.enable(system.index);
}

/// The line a run's summary carries while a system of its tick is off: `systems off: ` and
/// the labels, separated by `, `. Empty when `off` is, so an ordinary run's summary does not
/// change.
inline std::string systems_off_line(std::span<const std::string_view> off) {
    std::string line;
    for (const auto label : off)
        line += (line.empty() ? "systems off: " : ", ") + std::string(label);
    return line;
}

/// Index of the first row labelled `label` in `rows`, the rows of a debug menu as
/// kinetra::debug_row_labels or kinetra_lab::Session::debug_rows() list them: for a test or a
/// tool that clicks a row by its label instead of by a number kept up to date by hand.
/// Throws std::runtime_error that lists the labels present when no row has `label`: the menu
/// changed, or the wrong section is open.
inline std::size_t debug_row(std::span<const kinetra::DebugRowLabel> rows, std::string_view label) {
    for (std::size_t row = 0; row < rows.size(); ++row)
        if (rows[row].label == label)
            return row;
    std::string present;
    for (const auto &row : rows)
        present += (present.empty() ? "" : ", ") + row.label;
    throw std::runtime_error("The debug menu has no row '" + std::string(label) +
                             "'; its rows are: " + (present.empty() ? "none" : present));
}

} // namespace kinetra_lab
