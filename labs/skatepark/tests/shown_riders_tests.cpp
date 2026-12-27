#include "skatepark/shown_riders.h"

#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <set>
#include <vector>

using skatepark::ShownRiders;

namespace {

constexpr double frame = 1.0 / 60;
const std::vector<bool> all_seen(8, true), none_seen(8, false);

std::size_t any_of(std::mt19937 &random, std::size_t choices) {
    return static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(choices)));
}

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

TEST_CASE("Whatever is asked and seen, nobody in the picture appears or vanishes in one frame") {
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        ShownRiders riders(8, 4);
        std::size_t wanted = 4, followed = 0;
        std::vector<bool> seen(8, true);
        for (int i = 0; i < 6000; ++i) {
            if (any_of(random, 200) == 0)
                wanted = 1 + any_of(random, 8);
            if (any_of(random, 150) == 0) {
                const auto here = riders.all();
                followed = here[any_of(random, here.size())];
            }
            if (any_of(random, 40) == 0) {
                const auto rider = any_of(random, 8);
                seen[rider] = !seen[rider];
            }
            const auto before = riders;
            riders.advance(wanted, followed, seen, frame);
            REQUIRE(riders.shown(followed));
            REQUIRE(riders.share(followed) >= before.share(followed));
            const auto was = before.count(), now = riders.count();
            REQUIRE(now >= std::min(was, wanted));
            REQUIRE(now <= std::max(was, wanted));
            for (std::size_t rider = 0; rider < 8; ++rider) {
                const float change = std::abs(riders.share(rider) - before.share(rider));
                REQUIRE((!seen[rider] || change <= frame / ShownRiders::fade_seconds + 1e-6));
            }
        }
        for (int i = 0; i < 600; ++i)
            riders.advance(wanted, followed, seen, frame);
        CHECK(riders.settled(wanted));
    }
}

TEST_CASE("The next rider goes round everyone who is there, once each, by number") {
    ShownRiders riders(8, 8);
    std::vector<bool> seen(8, true);
    seen[1] = seen[4] = seen[6] = false;
    for (int i = 0; i < 3; ++i)
        riders.advance(5, 0, seen, frame);
    REQUIRE(riders.all() == std::vector<std::size_t>{0, 2, 3, 5, 7});
    std::set<std::size_t> met;
    std::size_t rider = 0;
    for (std::size_t number = 1; number <= 5; ++number) {
        CHECK(riders.number(rider) == number);
        CHECK(riders.shown(rider));
        met.insert(rider);
        rider = riders.next(rider);
    }
    CHECK(rider == 0);
    CHECK(met.size() == 5);
}

TEST_CASE("A rider asked back while fading away returns from where the fade was") {
    ShownRiders riders(8, 8);
    double at = 0;
    for (; riders.count() == 8; at += frame)
        riders.advance(7, 0, all_seen, frame);
    CHECK(at >= ShownRiders::patience_seconds - 2 * frame);
    for (int i = 0; i < 12; ++i)
        riders.advance(7, 0, all_seen, frame);
    const float faded = riders.share(7);
    CHECK(faded > 0.5f);
    CHECK(faded < 0.8f);
    riders.advance(8, 0, all_seen, frame);
    CHECK(riders.share(7) <= faded);
    CHECK(riders.share(7) > 0.5f);
}
