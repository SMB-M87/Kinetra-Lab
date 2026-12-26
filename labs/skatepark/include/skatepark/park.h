#pragma once

#include "skatepark/parts.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace skatepark {

using Park = std::vector<Part>;

inline constexpr std::size_t most_parts = 200;

struct Spot {
    kinetra::Vec2 place{};
    int turn{};
    friend bool operator==(const Spot &, const Spot &) = default;
};

struct ParkProblem {
    std::size_t part;
    std::optional<std::size_t> other;
    std::string text;
    bool under_the_grass{};
};

bool may_carry(const Part &lower, const Part &upper);
bool carries(const Part &lower, const Part &upper);
std::vector<ParkProblem> park_problems(const Park &park);
std::vector<ParkProblem> park_problems(const Park &park, std::span<const std::size_t> changed);
std::vector<std::size_t> standing_with(const Park &park, std::size_t part);
kinetra::Aabb park_extent(const Park &park);

Park reference_park();
Spot reference_start();

}
