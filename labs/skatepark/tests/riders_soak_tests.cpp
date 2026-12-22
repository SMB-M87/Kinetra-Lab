#include "riders_helpers.h"

#include <string>

using namespace skatepark;
using namespace skatepark::testing;

TEST_CASE("Eight riders ride the reference park for ten minutes and use every kind of part") {
    Watch watch(reference_park(), 8, 1);
    REQUIRE(watch.riders.count() == 8);
    watch.go(600);
    watch.check_ride();
    for (int index = 0; index < static_cast<int>(PartKind::count); ++index) {
        const auto kind = static_cast<PartKind>(index);
        CAPTURE(name(kind));
        if (kind == PartKind::ground || kind == PartKind::terrain)
            CHECK(watch.crossed(kind));
        else
            CHECK(watch.rides(kind) > 0);
    }
}

TEST_CASE("The same seed gives the same two minutes") {
    Riders one(reference_park(), 8, 5), same(reference_park(), 8, 5);
    for (int tick = 0; tick < 120 * feel::ticks_per_second; ++tick) {
        one.step();
        same.step();
        if (tick % feel::ticks_per_second == 0)
            REQUIRE(one.fingerprint() == same.fingerprint());
    }
    CHECK(one.fingerprint() == same.fingerprint());
}

TEST_CASE("Riders ride parks nobody drew: any parts, places and turns that fit") {
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        const auto park = random_park(seed, 10);
        REQUIRE(park_problems(park).empty());
        REQUIRE(park.size() > 5);
        Watch watch(park, 6, seed);
        REQUIRE(watch.riders.count() > 0);
        watch.go(60);
        watch.check_ride();
        std::uint64_t rides = 0;
        for (int kind = 0; kind < static_cast<int>(PartKind::count); ++kind)
            rides += watch.rides(static_cast<PartKind>(kind));
        CHECK(rides > 0);
    }
}

TEST_CASE("Riders ride one bare part: a floor, grass on hills, a bowl") {
    const auto only = [](PartKind kind) {
        auto park = reference_park();
        std::erase_if(park, [kind](const Part &part) { return part.kind != kind; });
        return park;
    };
    for (const auto &park :
         {Park{ground(20, 20)}, Park{ground(6, 6)}, only(PartKind::terrain), only(PartKind::bowl)}) {
        Watch watch(park, 8, 3);
        REQUIRE(watch.riders.count() > 0);
        watch.go(60);
        watch.check_ride();
    }
}
