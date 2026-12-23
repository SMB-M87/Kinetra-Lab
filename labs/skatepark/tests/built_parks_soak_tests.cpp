#include "built_parks.h"
#include "riders_helpers.h"
#include "watch_helpers.h"

#include "skatepark/watch_look.h"

#include <doctest/doctest.h>

#include <cstddef>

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
