#pragma once

#include <array>
#include <cstdint>
#include <random>

namespace evo {

inline constexpr float work_energy_share = .65f;

enum class Materials { empty, one_stone, two_stones, wedge };

enum class WedgeSite : std::uint8_t { gate, wall };

class WedgeMemory {
  public:
    WedgeSite choose(std::mt19937 &random) const;
    void observe(WedgeSite site, bool advanced, float rate);

    static WedgeMemory of(std::array<float, 2> values) {
        WedgeMemory memory;
        memory.value_ = values;
        return memory;
    }
    const std::array<float, 2> &values() const { return value_; }

  private:
    std::array<float, 2> value_{};
};

struct Crafting {
    Materials materials{Materials::empty};
    WedgeSite destination{WedgeSite::gate};
    WedgeMemory memory;
    double ready_at{};
};

}
