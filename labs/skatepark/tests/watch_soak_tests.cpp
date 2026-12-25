#include "build_helpers.h"
#include "watch_helpers.h"

#include <doctest/doctest.h>

#include <cstdint>

namespace {

void never_enter(const skatepark::Park &park, std::uint32_t first, std::uint32_t last) {
    skatepark::testing::Flight flight;
    for (std::uint32_t seed = first; seed <= last; ++seed) {
        CAPTURE(seed);
        flight.fly(park, seed, 60);
        CHECK(flight.closest > skatepark::look::camera_radius * 0.45f);
    }
    CHECK(flight.near > flight.frames / 50);
}

}

TEST_CASE("The cameras never enter the reference park's concrete, first half") {
    never_enter(skatepark::reference_park(), 1, 6);
}

TEST_CASE("The cameras never enter the reference park's concrete, second half") {
    never_enter(skatepark::reference_park(), 7, 12);
}

TEST_CASE("The cameras never enter the concrete of parks made by the builder") {
    for (const unsigned seed : {3u, 8u, 21u}) {
        CAPTURE(seed);
        const auto park = skatepark::testing::random_builder(seed, 60).park();
        REQUIRE(park.size() > 5);
        never_enter(park, seed, seed + 1);
    }
}
