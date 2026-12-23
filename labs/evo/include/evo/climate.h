#pragma once

#include <kinetra/simulation/math.h>

#include <cstdint>

namespace evo {

struct ClimateSettings {
    bool seasons{false};
    float year_seconds{1200};
    float swing{0.5f};
    float half_year_distance{160};

    bool operator==(const ClimateSettings &) const = default;
};

void validate(const ClimateSettings &settings);

class Climate {
  public:
    Climate(const ClimateSettings &settings, int ticks_per_second);

    float season(std::uint64_t tick, kinetra::Vec2 point) const;
    float richest() const { return 1 + settings_.swing; }

  private:
    ClimateSettings settings_;
    std::int64_t year_{};
};

}
