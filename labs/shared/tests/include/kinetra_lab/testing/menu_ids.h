#pragma once

#include <kinetra/view/debug_menu.h>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace kinetra_lab::testing {

struct MenuIds {
    std::map<std::string, std::string> labels, cards;
    std::vector<std::string> problems;
};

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
            const auto [card, first_card] = found.cards.emplace(row.id, row.card);
            if (!first_card && card->second != row.card)
                found.problems.push_back("the row " + row.id + " has the card '" + card->second +
                                         "' and later '" + row.card + "'");
        }
        if (!found.problems.empty())
            return found;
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
        next->action();
    }
    found.problems.push_back("the walk did not end within " + std::to_string(builds) + " builds");
    return found;
}

template <class Catalog>
std::vector<std::string> rows_without_card(const MenuIds &menu, const Catalog &catalog) {
    std::vector<std::string> missing;
    for (const auto &[id, card] : menu.cards)
        if (!catalog.contains(card))
            missing.push_back("the row " + id + " has no card '" + card + "'");
    return missing;
}

}
