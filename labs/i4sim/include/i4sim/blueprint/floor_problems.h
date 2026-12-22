#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"

#include <optional>
#include <vector>

namespace i4sim {
enum class FloorProblemKind {
    no_movers,
    station_missing,
    mover_blocked,
    stop_unreachable,
};
struct FloorProblem {
    FloorProblemKind kind{};
    std::optional<Piece> piece;
    std::optional<int> cell;
    std::optional<Model> model;
    bool operator==(const FloorProblem &) const = default;
};
std::vector<FloorProblem> floor_problems(const Blueprint &floor);
}
