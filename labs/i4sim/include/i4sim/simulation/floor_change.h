#pragma once

#include <cstddef>
#include <cstdint>

namespace i4sim {
struct Blueprint;
class Simulation;

struct FloorChange {
    std::uint64_t tick{};
    std::size_t added{}, moved{}, removed{};
    friend bool operator==(const FloorChange &, const FloorChange &) = default;
};

Simulation changed_floor(const Simulation &simulation, Blueprint floor);
}
