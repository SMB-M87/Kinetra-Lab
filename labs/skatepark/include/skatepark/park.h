#pragma once

#include "skatepark/parts.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace skatepark {

using Park = std::vector<Part>;

inline constexpr std::size_t most_parts = 200;

struct Spot {
    kinetra::Vec2 place{};
    int turn{};
};

struct ParkProblem {
    std::size_t part;
    std::optional<std::size_t> other;
    std::string text;
};

bool carries(const Part &lower, const Part &upper);
std::vector<ParkProblem> park_problems(const Park &park);
kinetra::Aabb park_extent(const Park &park);

Park reference_park();
Spot reference_start();

}
