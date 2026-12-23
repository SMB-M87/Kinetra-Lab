#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/testing/showcase.h"

#include <filesystem>
#include <vector>

namespace i4sim::test {
inline std::vector<std::filesystem::path> shipped_floors() {
    auto files = discover_blueprints(blueprint_directory());
    for (auto &file : discover_blueprints(blueprint_directory() / "showcase"))
        files.push_back(file);
    return files;
}
inline std::vector<std::filesystem::path> all_floors() {
    auto files = shipped_floors();
    for (auto &file : discover_blueprints(KINETRA_I4SIM_TEST_FIXTURE_DIR))
        files.push_back(file);
    return files;
}
inline std::vector<int> blocked_cells(const Blueprint &blueprint) {
    const detail::FloorPlan plan(blueprint);
    std::vector<int> cells;
    for (int cell = 0; cell < plan.grid().width() * plan.grid().height(); ++cell)
        if (plan.grid().blocked(cell))
            cells.push_back(cell);
    return cells;
}
}
