#include "built_parks.h"
#include "riders_helpers.h"
#include "watch_helpers.h"

#include "skatepark/watch_look.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>

using namespace skatepark;
using namespace skatepark::testing;

namespace {

void ride_there(std::size_t which) {
    const auto parks = built_parks();
    const auto &kept = parks.at(which);
    CAPTURE(kept.name);
    const auto wanted =
        Viewer(desktop, kept.park, {.riders = look::rider_choices.front()}).session->riders().count();
    REQUIRE(wanted > 0);
    Watch watch(kept.park, wanted, 1);
    REQUIRE(watch.riders.count() == wanted);
    watch.go(120);
    MESSAGE(kept.name << ": " << wanted << " riders, longest stay " << watch.longest << " s, nearest "
                      << watch.nearest << " m");
    CHECK(watch.falls() == 0);
    CHECK(watch.nearest >= 2 * Riders::room);
    CHECK(watch.on_the_grass == 0);
    for (std::size_t rider = 0; rider < wanted; ++rider) {
        CAPTURE(rider);
        std::uint32_t over_parts = 0;
        for (std::size_t part = 0; part < kept.park.size(); ++part)
            if (kept.park[part].kind != PartKind::ground)
                over_parts += watch.riders.rides(rider)[part];
        CHECK(over_parts > 0);
    }
}

std::size_t riders_without_a_part(const Watch &watch) {
    std::size_t without = 0;
    for (std::size_t rider = 0; rider < watch.riders.count(); ++rider) {
        std::uint32_t over_parts = 0;
        for (std::size_t part = 0; part < watch.park.size(); ++part)
            if (watch.park[part].kind != PartKind::ground)
                over_parts += watch.riders.rides(rider)[part];
        without += over_parts == 0 ? 1 : 0;
    }
    return without;
}

void ride_five_times(std::size_t which, std::size_t may_only_go_down) {
    const auto parks = built_parks();
    const auto &kept = parks.at(which);
    CAPTURE(kept.name);
    const auto wanted =
        Viewer(desktop, kept.park, {.riders = look::rider_choices.front()}).session->riders().count();
    REQUIRE(wanted > 0);
    std::size_t without = 0;
    for (const std::uint32_t seed : {1u, 2u, 3u, 4u, 5u}) {
        CAPTURE(seed);
        Watch watch(kept.park, wanted, seed);
        REQUIRE(watch.riders.count() == wanted);
        watch.go(120);
        CHECK(watch.falls() == 0);
        CHECK(watch.nearest >= 2 * Riders::room);
        CHECK(watch.on_the_grass == 0);
        const auto here = riders_without_a_part(watch);
        MESSAGE(kept.name << ", seed " << seed << ": " << here << " of " << wanted
                          << " riders without a part, fingerprint " << watch.riders.fingerprint());
        without += here;
    }
    CHECK(without <= may_only_go_down);
}

}

TEST_CASE("Nobody falls or touches in the built parks: the yard") {
    ride_there(0);
}

TEST_CASE("Nobody falls or touches in the built parks: the long line") {
    ride_there(1);
}

TEST_CASE("Nobody falls or touches in the built parks: the plaza") {
    ride_there(2);
}

TEST_CASE("Nobody falls or touches in the built parks: the park with quarters all around") {
    ride_there(3);
}

TEST_CASE("Nobody falls or touches in the built parks: the park where everything stands aslant") {
    ride_there(4);
}

TEST_CASE("Nobody falls or touches in the built parks: the two yards") {
    ride_there(5);
}

TEST_CASE("Nobody falls or touches in the built parks: the bowl") {
    ride_there(6);
}

TEST_CASE("Nobody falls or touches in the built parks: the standard park with parts taken out") {
    ride_there(7);
}

TEST_CASE("Nobody falls or touches in the built parks: the crowded square") {
    ride_there(8);
}

TEST_CASE("Nobody falls or touches in the built parks: the biggest park") {
    ride_there(9);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the long line") {
    ride_five_times(1, 0);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the plaza") {
    ride_five_times(2, 0);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the park where everything stands aslant") {
    ride_five_times(4, 0);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the two yards") {
    ride_five_times(5, 0);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the standard park with parts taken out") {
    ride_five_times(7, 0);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the crowded square") {
    ride_five_times(8, 0);
}

TEST_CASE("Every rider rides a part in 120 s, five times over: the biggest park") {
    ride_five_times(9, 0);
}

TEST_CASE("Riders without a part may only become fewer, few parts here have lines: the yard") {
    ride_five_times(0, 1);
}

TEST_CASE("Riders without a part may only become fewer, few parts here have lines: the park with quarters "
          "all around") {
    ride_five_times(3, 2);
}

TEST_CASE("Riders without a part may only become fewer, few parts here have lines: the bowl") {
    ride_five_times(6, 3);
}
