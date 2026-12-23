#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace dotio {
class Simulation;

class Arrivals {
  public:
    void before_streaming(Simulation &simulation);
    void after_streaming(Simulation &simulation, std::uint64_t tick);
    void clear() { slots_.clear(); }
    std::optional<std::uint64_t> tick(std::size_t slot) const;

  private:
    struct Slot {
        std::uint64_t generation{};
        std::optional<std::uint64_t> arrived;
    };
    std::vector<Slot> slots_;
};
}
