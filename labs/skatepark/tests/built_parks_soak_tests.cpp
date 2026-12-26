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

std::size_t riders_there(const Park &park) {
    return Viewer(desktop, park, {.riders = look::rider_choices.front()}).session->riders().count();
}

void keep_moving_there(std::size_t which) {
    const auto parks = built_parks();
    const auto &kept = parks.at(which);
    CAPTURE(kept.name);
    const auto wanted = riders_there(kept.park);
    REQUIRE(wanted > 0);
    for (const std::uint32_t seed : {2u, 3u, 4u, 5u, 9u}) {
        CAPTURE(seed);
        Watch watch(kept.park, wanted, seed);
        REQUIRE(watch.riders.count() == wanted);
        watch.go(60);
        watch.check_ride();
    }
}

void ride_there(std::size_t which) {
    const auto parks = built_parks();
    const auto &kept = parks.at(which);
    CAPTURE(kept.name);
    const auto wanted = riders_there(kept.park);
    REQUIRE(wanted > 0);
    Watch watch(kept.park, wanted, 1);
    REQUIRE(watch.riders.count() == wanted);
    watch.go(120);
    MESSAGE(kept.name << ": " << wanted << " riders, longest stay " << watch.longest << " s, nearest "
                      << watch.nearest << " m");
    watch.check_ride();
    for (std::size_t rider = 0; rider < wanted; ++rider) {
        CAPTURE(rider);
        std::uint32_t over_parts = 0;
        for (std::size_t part = 0; part < kept.park.size(); ++part)
            if (kept.park[part].kind != PartKind::ground)
                over_parts += watch.riders.rides(rider)[part];
        CHECK(over_parts > 0);
    }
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

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the yard") {
    keep_moving_there(0);
}

TEST_CASE(
    "Nobody stands still for more than five seconds in the built parks, over five seeds: the long line") {
    keep_moving_there(1);
}

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the plaza") {
    keep_moving_there(2);
}

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the park with "
          "quarters all around") {
    keep_moving_there(3);
}

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the park "
          "where everything stands aslant") {
    keep_moving_there(4);
}

TEST_CASE(
    "Nobody stands still for more than five seconds in the built parks, over five seeds: the two yards") {
    keep_moving_there(5);
}

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the bowl") {
    keep_moving_there(6);
}

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the standard "
          "park with parts taken out") {
    keep_moving_there(7);
}

TEST_CASE("Nobody stands still for more than five seconds in the built parks, over five seeds: the crowded "
          "square") {
    keep_moving_there(8);
}

TEST_CASE(
    "Nobody stands still for more than five seconds in the built parks, over five seeds: the biggest park") {
    keep_moving_there(9);
}
