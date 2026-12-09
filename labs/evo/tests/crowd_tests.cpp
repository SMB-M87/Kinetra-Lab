#include "evo/crowd.h"

#include <doctest/doctest.h>

#include <stdexcept>

TEST_CASE("a crowd's world grows with its population at the density of the lab's game") {
    const evo::WorldSettings base;
    const auto same = evo::crowd_settings(base, evo::crowd_reference_population);
    CHECK(same.half_extents.x == doctest::Approx(base.half_extents.x));
    CHECK(same.food_limit == base.food_limit);
    CHECK(same.founders == evo::crowd_reference_population);
    CHECK(same.population_limit == evo::crowd_reference_population);

    const auto large = evo::crowd_settings(base, 4 * evo::crowd_reference_population);
    // Four times the creatures: twice the width and height, four times the food and rocks.
    CHECK(large.half_extents.x == doctest::Approx(2 * base.half_extents.x));
    CHECK(large.half_extents.y == doctest::Approx(2 * base.half_extents.y));
    CHECK(large.rocks == 4 * base.rocks);
    CHECK(large.food_per_second == doctest::Approx(4 * base.food_per_second));
    CHECK(large.food_limit == 4 * base.food_limit);
    CHECK(large.food_at_start == 4 * base.food_at_start);
    // A meadow that does not settle keeps its material untouched.
    CHECK(large.material_limit == base.material_limit);
    // Every rule other than the size stays the lab's.
    CHECK(large.lifespan == base.lifespan);
    CHECK(large.sense.radii == base.sense.radii);
}

TEST_CASE("a settling crowd's material grows with it too") {
    evo::WorldSettings base;
    base.habitat = evo::Habitat::open;
    base.settling = true;
    const auto large = evo::crowd_settings(base, 3 * evo::crowd_reference_population);
    CHECK(large.material_per_second == doctest::Approx(3 * base.material_per_second));
    CHECK(large.material_limit == 3 * base.material_limit);
    CHECK(large.habitat == evo::Habitat::open);
}

TEST_CASE("a crowd needs a creature and settings a world accepts") {
    CHECK_THROWS_AS(evo::crowd_settings({}, 0), std::invalid_argument);
    evo::WorldSettings broken;
    broken.lifespan = -1;
    CHECK_THROWS_AS(evo::crowd_settings(broken, 10), std::invalid_argument);
}
