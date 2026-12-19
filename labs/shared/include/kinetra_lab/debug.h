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

namespace kinetra_lab {

struct RowCard {
    std::string_view label, card;
};

inline void name_cards(std::vector<kinetra::DebugEntry> &entries, std::size_t first,
                       std::span<const RowCard> cards) {
    for (auto row = entries.begin() + static_cast<std::ptrdiff_t>(first); row != entries.end(); ++row)
        for (const auto &named : cards)
            if (row->card.empty() && row->label == named.label)
                row->card = named.card;
}

inline kinetra::DebugEntry zoom_entry(kinetra::ZoomControl &zoom) {
    return zoom.entry("ZOOM", 1);
}

inline constexpr std::uint64_t slowest_ups = 1, fastest_ups = 1000000;

inline constexpr double tick_share = 0.75;

inline kinetra::DebugEntry ups_entry(std::uint64_t &ups, int depth = 1) {
    return kinetra::debug_rate(
        "UPS", [&ups] { return ups; }, [&ups](std::uint64_t value) { ups = value; }, slowest_ups, fastest_ups,
        depth);
}

inline void add_run_rows(std::vector<kinetra::DebugEntry> &entries, kinetra::TimeControl &time) {
    entries.push_back({.label = "RUNNING",
                       .action = [&time] { time.toggle_pause(); },
                       .kind = kinetra::DebugEntryKind::check,
                       .active = [&time] { return !time.paused(); },
                       .depth = 1});
    entries.push_back({.label = "SINGLE TICK", .action = [&time] { time.request_step(); }, .depth = 1});
}

inline void name_rows(std::vector<kinetra::DebugEntry> &entries, std::string_view lab,
                      std::size_t first = 0) {
    std::string section = "menu";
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

}
