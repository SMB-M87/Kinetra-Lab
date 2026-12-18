#pragma once

#include <kinetra/view/debug_menu.h>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

/// A test's walk through every section and list of a lab's debug menu, to check the rows' ids
/// (kinetra::DebugEntry::id, kinetra_lab::name_rows()) over all of them.
namespace kinetra_lab::testing {

/// What menu_ids() found: every id with its row's label, and each problem in words.
struct MenuIds {
    std::map<std::string, std::string> labels;
    std::vector<std::string> problems;
};

/// Opens every section and list of the debug menu that `build` returns as it stands, and
/// clicks every check and choice row once, so rows that a setting shows appear too; buttons,
/// such as RESET PARAMETERS or RESTART, are never clicked. Over every set of rows it saw, it
/// reports as a problem a row without an id, an id that kinetra::debug_id_valid() refuses, an id
/// on two rows of one menu (kinetra::duplicate_debug_ids()), and an id whose label differs
/// between two menus, which two different rows sharing it would show. At most `builds` builds.
template <class Build> MenuIds menu_ids(Build build, std::size_t builds = 2000) {
    MenuIds found;
    std::set<std::string> clicked, exhausted;
    for (std::size_t round = 0; round < builds; ++round) {
        auto rows = build();
        for (const auto &id : kinetra::duplicate_debug_ids(rows))
            found.problems.push_back("two rows of one menu share " + id);
        for (const auto &row : rows) {
            if (row.id.empty() || !kinetra::debug_id_valid(row.id)) {
                found.problems.push_back("the row '" + row.label + "' has the id '" + row.id + "'");
                continue;
            }
            const auto [at, added] = found.labels.emplace(row.id, row.label);
            if (!added && at->second != row.label)
                found.problems.push_back("the rows '" + at->second + "' and '" + row.label + "' share " +
                                         row.id);
        }
        if (!found.problems.empty())
            return found;
        // A check or a choice not clicked yet, in the order of the rows.
        kinetra::DebugEntry *next = nullptr;
        for (auto &row : rows)
            if (row.action && row.kind != kinetra::DebugEntryKind::group &&
                row.kind != kinetra::DebugEntryKind::button && !clicked.contains(row.id)) {
                next = &row;
                break;
            }
        if (next) {
            clicked.insert(next->id);
            next->action();
            continue;
        }
        // Nothing new under the open sections and lists: on to the first closed one left.
        for (auto &row : rows)
            if (row.kind == kinetra::DebugEntryKind::group && row.active && row.active())
                exhausted.insert(row.id);
        for (auto &row : rows)
            if (row.kind == kinetra::DebugEntryKind::group && row.action && !exhausted.contains(row.id) &&
                !(row.active && row.active())) {
                next = &row;
                break;
            }
        if (!next)
            return found;
        // Exhausted once it stands open with nothing new under it; a list a choice closed opens again.
        next->action();
    }
    found.problems.push_back("the walk did not end within " + std::to_string(builds) + " builds");
    return found;
}

} // namespace kinetra_lab::testing
