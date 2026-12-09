#include "evo/crowd.h"

#include <cmath>
#include <stdexcept>

namespace evo {

namespace {

/// `count` scaled by `share`, rounded to the nearest whole number.
int scaled(int count, double share) {
    return static_cast<int>(std::lround(count * share));
}

} // namespace

WorldSettings crowd_settings(WorldSettings base, int population) {
    if (population < 1)
        throw std::invalid_argument("A crowd needs at least one creature");
    const double share = static_cast<double>(population) / crowd_reference_population;
    // Area grows with the share, so each side with its square root: the density stays.
    const auto side = static_cast<float>(std::sqrt(share));
    base.half_extents = base.half_extents * side;
    base.rocks = scaled(base.rocks, share);
    base.food_per_second = static_cast<float>(base.food_per_second * share);
    base.food_limit = scaled(base.food_limit, share);
    base.food_at_start = scaled(base.food_at_start, share);
    base.flow.open_fruit_budget = static_cast<float>(base.flow.open_fruit_budget * share);
    if (base.settling) {
        base.material_per_second = static_cast<float>(base.material_per_second * share);
        base.material_limit = scaled(base.material_limit, share);
    }
    base.founders = population;
    base.population_limit = population;
    validate(base);
    return base;
}

} // namespace evo
