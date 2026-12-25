#include "skatepark/shown_riders.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <vector>

using skatepark::ShownRiders;

namespace {

constexpr double frame = 1.0 / 60;
const std::vector<bool> all_seen(8, true), none_seen(8, false);

}

TEST_CASE("Riders out of view come and go at once, whole") {
    ShownRiders riders(8, 4);
    CHECK(riders.all() == std::vector<std::size_t>{0, 1, 2, 3});
    for (int i = 0; i < 4; ++i)
        riders.advance(8, 0, none_seen, frame);
    CHECK(riders.settled(8));
    for (int i = 0; i < 4; ++i)
        riders.advance(4, 0, none_seen, frame);
    CHECK(riders.settled(4));
    CHECK(riders.all() == std::vector<std::size_t>{0, 1, 2, 3});
}

TEST_CASE("Whoever is out of view comes or goes before anyone in the picture") {
    ShownRiders riders(8, 8);
    std::vector<bool> seen(8, true);
    seen[2] = seen[5] = false;
    for (int i = 0; i < 60; ++i)
        riders.advance(4, 0, seen, frame);
    CHECK(riders.all() == std::vector<std::size_t>{0, 1, 3, 4, 6, 7});
    CHECK(riders.share(7) == 1.f);
    CHECK_FALSE(riders.settled(4));
}

TEST_CASE("With everyone in the picture riders wait a moment and then fade") {
    ShownRiders riders(8, 4);
    double at = 0;
    float before = 0;
    for (; at < ShownRiders::patience_seconds - 0.1; at += frame)
        riders.advance(8, 0, all_seen, frame);
    CHECK(riders.count() == 4);
    for (; at < ShownRiders::patience_seconds + 2 * ShownRiders::fade_seconds; at += frame) {
        riders.advance(8, 0, all_seen, frame);
        REQUIRE(riders.share(4) - before <= 0.05f);
        before = riders.share(4);
    }
    CHECK(riders.settled(8));
}

TEST_CASE("The followed rider never goes, and is numbered among those who stay") {
    for (const bool seen : {false, true}) {
        CAPTURE(seen);
        ShownRiders riders(8, 8);
        for (int i = 0; i < 600; ++i) {
            riders.advance(2, 7, seen ? all_seen : none_seen, frame);
            REQUIRE(riders.shown(7));
            REQUIRE(riders.share(7) == 1.f);
        }
        CHECK(riders.all() == std::vector<std::size_t>{0, 7});
        CHECK(riders.number(7) == 2);
        CHECK(riders.next(7) == 0);
        CHECK(riders.next(0) == 7);
    }
}

TEST_CASE("A crowd smaller than the number wanted is settled when everyone is there") {
    ShownRiders riders(3, 4);
    CHECK(riders.count() == 3);
    CHECK(riders.settled(4));
    riders.advance(8, 0, {true, true, true}, 60);
    CHECK(riders.settled(8));
    ShownRiders nobody(0, 4);
    nobody.advance(4, {}, {}, frame);
    CHECK(nobody.settled(4));
}
