#include "built_parks.h"
#include "riders_helpers.h"

#include <future>
#include <string>
#include <thread>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;

void three_riders_keep_moving(std::uint32_t seed) {
    CAPTURE(seed);
    Watch watch(bump_aslant(12), 3, seed);
    REQUIRE(watch.riders.count() == 3);
    watch.go(60);
    watch.check_ride();
}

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

TEST_CASE("Three riders who share the only part all ride it within a minute, and nobody waits long") {
    const auto park = bump_aslant(12);
    REQUIRE(park_problems(park).empty());
    for (std::uint32_t seed = 1; seed <= 14; ++seed) {
        CAPTURE(seed);
        Watch watch(park, 3, seed);
        REQUIRE(watch.riders.count() == 3);
        watch.go(60);
        watch.check_ride_whatever_the_stays();
        for (std::size_t rider = 0; rider < watch.riders.count(); ++rider) {
            CAPTURE(rider);
            CHECK(watch.riders.rides(rider)[1] > 0);
        }
    }
}

TEST_CASE("Whoever is held up rolls straight out, ahead or behind, before 5 s") {
    three_riders_keep_moving(213);
    three_riders_keep_moving(241);
}

TEST_CASE("Whoever stands still thinks a plan through to its end and leaves before 5 s") {
    three_riders_keep_moving(49);
}

TEST_CASE("Whoever rolled off the floor on a short move tries the other way, and leaves before 5 s") {
    three_riders_keep_moving(282);
}

TEST_CASE("Riders who fill a small floor keep moving, as on a large one") {
    for (const float side : {9.f, 12.f})
        for (const std::uint32_t seed : {1u, 2u, 3u}) {
            CAPTURE(side);
            CAPTURE(seed);
            Watch watch({ground(side, side)}, 8, seed);
            REQUIRE(watch.riders.count() > 1);
            watch.go(60);
            watch.check_ride();
        }
}

TEST_CASE("Two riders on a bare floor of 8 by 8 m keep moving, whichever way they are dealt") {
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        Watch watch({ground(8, 8)}, 8, seed);
        REQUIRE(watch.riders.count() == 2);
        watch.go(60);
        watch.check_ride();
    }
}

TEST_CASE("Riders on a floor too narrow to turn on keep moving") {
    for (const std::uint32_t seed : {1u, 84u, 93u, 116u}) {
        CAPTURE(seed);
        Watch watch({ground(40, 3)}, 8, seed);
        REQUIRE(watch.riders.count() > 1);
        watch.go(60);
        watch.check_ride();
    }
}

TEST_CASE("Eight riders keep moving between twelve parts nobody drew") {
    for (std::uint32_t seed = 31; seed <= 36; ++seed) {
        CAPTURE(seed);
        const auto park = random_park(seed, 12, 30);
        REQUIRE(park_problems(park).empty());
        Watch watch(park, 8, seed);
        REQUIRE(watch.riders.count() == 8);
        watch.go(60);
        watch.check_ride();
    }
}

TEST_CASE("Sixteen riders, the most the command line takes, neither fall nor touch nor stand still long") {
    Watch watch(reference_park(), 16, 2);
    REQUIRE(watch.riders.count() == 16);
    watch.go(120);
    watch.check_ride();
}

namespace {

struct TwoHalves {
    std::size_t riders{};
    bool starts_on_the_bumps_floor{};
    std::uint64_t bump_at_first{}, bump_after_that{}, far_rail{};
};

TwoHalves ride_two_halves(const Park &park, std::uint32_t seed) {
    constexpr int half = 30;
    Watch watch(park, 6, seed);
    TwoHalves seen{.riders = watch.riders.count()};
    for (std::size_t i = 0; i < watch.riders.count(); ++i)
        seen.starts_on_the_bumps_floor |= place_of(watch.riders.rider(i)).x < 0;
    watch.go(half);
    seen.bump_at_first = watch.rides(PartKind::speed_bump);
    watch.go(half);
    seen.bump_after_that = watch.rides(PartKind::speed_bump) - seen.bump_at_first;
    seen.far_rail = watch.rides(PartKind::square_rail);
    return seen;
}

std::vector<TwoHalves> ride_on_threads(const Park &park, std::uint32_t first_seed, std::size_t seeds) {
    const std::size_t threads = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 4);
    std::vector<TwoHalves> all(seeds);
    std::vector<std::future<void>> rides;
    for (std::size_t thread = 0; thread < threads; ++thread)
        rides.push_back(std::async(std::launch::async, [&all, &park, first_seed, threads, thread] {
            for (std::size_t i = thread; i < all.size(); i += threads)
                all[i] = ride_two_halves(park, first_seed + static_cast<std::uint32_t>(i));
        }));
    for (auto &each : rides)
        each.get();
    return all;
}

}

TEST_CASE("After 5 s for each rider whoever has not ridden a part goes first no longer, and the others ride "
          "more") {
    constexpr std::uint32_t first_seed = 61, last_seed = 120;
    constexpr int most_seeds_without_more_rides = 12, most_seeds_that_reach_the_far_rail = 15,
                  fewest_seeds_with_a_rider_on_the_bumps_floor = 55;
    auto left = ground(16, 16), right = ground(16, 16);
    left.place = {-12, 0};
    right.place = {12, 0};
    auto bump = bump_aslant(16)[1];
    bump.place = left.place;
    auto far_rail = offered(PartKind::square_rail);
    far_rail.place = {19.7f, 0};
    far_rail.turn = 2;
    const Park park{left, right, bump, far_rail};
    REQUIRE(park_problems(park).empty());

    const auto all = ride_on_threads(park, first_seed, last_seed - first_seed + 1);
    REQUIRE(all.size() == 60);
    int without_more_rides = 0, reach_the_far_rail = 0, with_a_rider_on_the_bumps_floor = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto &seen = all[i];
        CAPTURE(first_seed + i);
        CHECK(seen.riders == 6);
        without_more_rides += seen.bump_after_that > seen.bump_at_first ? 0 : 1;
        reach_the_far_rail += seen.far_rail > 0 ? 1 : 0;
        with_a_rider_on_the_bumps_floor += seen.starts_on_the_bumps_floor ? 1 : 0;
        if (seen.starts_on_the_bumps_floor)
            CHECK(seen.bump_at_first > 0);
    }
    MESSAGE("seeds without more rides of the bump: ", without_more_rides);
    MESSAGE("seeds that reach the far rail: ", reach_the_far_rail);
    MESSAGE("seeds with a rider on the bump's floor: ", with_a_rider_on_the_bumps_floor);
    CHECK(without_more_rides <= most_seeds_without_more_rides);
    const bool the_far_rail_stays_out_of_reach_for_most =
        reach_the_far_rail <= most_seeds_that_reach_the_far_rail;
    CHECK_MESSAGE(the_far_rail_stays_out_of_reach_for_most, "premise of the scene, not the rule under test");
    CHECK(with_a_rider_on_the_bumps_floor >= fewest_seeds_with_a_rider_on_the_bumps_floor);
}

TEST_CASE("Riders whose own part nobody can ride do not keep the others from riding theirs") {
    const auto rides_of_the_kicker = [](bool rail_at_the_far_edge) {
        Site site;
        site.floor(2, 2, {-15, 0}).floor(2, 2, {15, 0}).put(PartKind::kicker, -15, 0);
        if (rail_at_the_far_edge)
            site.put(PartKind::square_rail, 24.7f, 0, 2);
        const auto park = site.named("Two floors", {-20, 0}).park;
        std::uint64_t rides = 0;
        for (const std::uint32_t seed : {1u, 2u}) {
            Watch watch(park, 8, seed);
            REQUIRE(watch.riders.count() == 8);
            watch.go(40);
            const auto at_first = watch.rides(PartKind::kicker);
            watch.go(40);
            rides += watch.rides(PartKind::kicker) - at_first;
            watch.check_ride();
        }
        return rides;
    };
    const auto with_the_rail = rides_of_the_kicker(true), without_it = rides_of_the_kicker(false);
    CAPTURE(with_the_rail);
    CAPTURE(without_it);
    CHECK(2 * with_the_rail >= without_it);
}
