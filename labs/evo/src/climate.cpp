#include "evo/climate.h"

#include <kinetra/simulation/clock.h>

#include <stdexcept>

namespace evo {

void validate(const ClimateSettings &settings) {
    const auto within = [](float value, float least, float most) { return value >= least && value <= most; };
    if (!(within(settings.year_seconds, 4, 1e6f) && within(settings.swing, 0, 1) &&
          within(settings.half_year_distance, 1, 1e6f)))
        throw std::invalid_argument("Invalid settings of the seasons");
}

Climate::Climate(const ClimateSettings &settings, int ticks_per_second)
    : settings_(settings),
      year_(static_cast<std::int64_t>(kinetra::ticks_in(static_cast<double>(settings.year_seconds),
                                                        static_cast<double>(ticks_per_second)))) {
}

float Climate::season(std::uint64_t tick, kinetra::Vec2 point) const {
    const auto half = year_ / 2;
    const double half_years_ahead =
        static_cast<double>(point.y) / static_cast<double>(settings_.half_year_distance);
    const auto ahead = static_cast<std::int64_t>(half_years_ahead * static_cast<double>(half));
    const auto now = static_cast<std::int64_t>(tick % static_cast<std::uint64_t>(year_));
    const auto phase = (now + year_ / 4 + ahead % year_ + year_) % year_;
    const float summer = phase < half ? static_cast<float>(phase) / static_cast<float>(half)
                                      : static_cast<float>(year_ - phase) / static_cast<float>(year_ - half);
    return kinetra::lerp(1 - settings_.swing, 1 + settings_.swing, summer);
}

}
