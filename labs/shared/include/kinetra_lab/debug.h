#pragma once

#include <kinetra/view/debug_menu.h>
#include <kinetra/view/debug_steer.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/zoom_control.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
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
/// a row of SIMULATION, at depth 1 (kinetra::ZoomControl::entry).
inline kinetra::DebugEntry zoom_entry(kinetra::ZoomControl &zoom) {
    return zoom.entry("ZOOM", 1);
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

/// Appends the first two rows of every Lab application's SIMULATION section over the lab's
/// `time`, which the rows borrow, so its rows, keys and toolbar buttons share one state
/// (SMB-M87/Kinetra-Lab#728): RUNNING, a check that is on while `time` is not paused and
/// toggles its pause, and SINGLE TICK, a command that queues one tick
/// (kinetra::TimeControl::request_step()), which pauses; both at depth 1. A click acts on `time`
/// at once; the lab's next frame runs it. The UPS row stays the base rate that `time`'s speed is
/// a factor on.
inline void add_run_rows(std::vector<kinetra::DebugEntry> &entries, kinetra::TimeControl &time) {
    entries.push_back({.label = "RUNNING",
                       .action = [&time] { time.toggle_pause(); },
                       .kind = kinetra::DebugEntryKind::check,
                       .active = [&time] { return !time.paused(); },
                       .depth = 1});
    entries.push_back({.label = "SINGLE TICK", .action = [&time] { time.request_step(); }, .depth = 1});
}

/// Gives every row of `entries` from `first` on that has no id yet (kinetra::DebugEntry::id)
/// one from its place in the menu of the lab `lab` (`demo`, `dotio`, `i4sim`, `evo`), each part
/// kinetra::debug_id_part() of a label:
///
/// - a section heading (a group at depth 0): `<lab>.sections.<heading>`;
/// - any other row at depth 0, such as RESET PARAMETERS below the sections:
///   `<lab>.commands.<label>`;
/// - a row of a section (depth 1): `<lab>.<section>.<label>`, or `<lab>.menu.<label>` above
///   every section;
/// - a deeper row, such as a list's value or a layer's part: the id of the latest row above it
///   one level up, a dot and its label (`demo.motion.avoidance.reciprocal`); a row with no such
///   row since the last shallower one (a level skipped) is named as a row of its section.
///
/// An id set before stays, so a row whose label changes with its state sets its own. Call it
/// after the menu's rows are built and before kinetra::log_swaps(), which copies the ids. Ids
/// stay as stable as the labels they come from; a test over every section and list of a lab
/// checks that they are unique (kinetra::duplicate_debug_ids).
inline void name_rows(std::vector<kinetra::DebugEntry> &entries, std::string_view lab,
                      std::size_t first = 0) {
    std::string section = "menu";
    // The ids of the latest row at each depth above the current one, to name deeper rows.
    std::vector<std::string> above;
    for (std::size_t at = 0; at < entries.size(); ++at) {
        auto &row = entries[at];
        const auto depth = static_cast<std::size_t>(row.depth < 0 ? 0 : row.depth);
        const auto part = kinetra::debug_id_part(row.label);
        if (depth == 0)
            section = row.kind == kinetra::DebugEntryKind::group ? part : "commands";
        if (at >= first && row.id.empty()) {
            if (depth == 0)
                row.id = std::string(lab) +
                         (row.kind == kinetra::DebugEntryKind::group ? ".sections." : ".commands.") + part;
            else if (depth == 1 || above.size() < depth || above[depth - 1].empty())
                row.id = std::string(lab) + "." + section + "." + part;
            else
                row.id = above[depth - 1] + "." + part;
        }
        above.resize(depth + 1);
        above[depth] = row.id;
    }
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
