#include "riders_helpers.h"

#include <kinetra/simulation/math.h>

#include <set>

using namespace skatepark;
using namespace skatepark::testing;

TEST_CASE(
    "Riders ride a small park without a fall, a collision or a long wait, with the controls of a rider") {
    const auto park = small_park();
    REQUIRE(park_problems(park).empty());
    Watch watch(park, 3, 1);
    REQUIRE(watch.riders.count() == 3);
    Riders again(park, 3, 1), other(park, 3, 2);
    CHECK(again.fingerprint() == watch.riders.fingerprint());
    std::vector<Rider> plain;
    for (std::size_t i = 0; i < watch.riders.count(); ++i)
        plain.push_back(watch.riders.rider(i));
    for (int second = 0; second < 12; ++second) {
        const auto before = watch.riders.ticks();
        watch.go(1);
        CHECK(watch.riders.ticks() == before + feel::ticks_per_second);
    }
    for (int tick = 0; tick < 3 * feel::ticks_per_second; ++tick) {
        again.step();
        other.step();
        for (std::size_t i = 0; i < plain.size(); ++i)
            plain[i].step(again.scene(), again.controls(i));
    }
    for (std::size_t i = 0; i < plain.size(); ++i)
        CHECK(plain[i].state().fingerprint() == again.rider(i).state().fingerprint());
    CHECK(again.fingerprint() != other.fingerprint());
    Watch short_ride(park, 3, 1);
    short_ride.go(3);
    CHECK(short_ride.riders.fingerprint() == again.fingerprint());
    watch.check_ride();
    CHECK(watch.rides(PartKind::kicker) + watch.rides(PartKind::pad) > 0);
}

TEST_CASE("A park without level ground has no riders, and a small one has fewer than asked") {
    for (const auto &park : {Park{}, Park{ground(1, 1)}, Park{ground(40, 1)}}) {
        Riders riders(park, 8, 1);
        CHECK(riders.count() == 0);
        const auto print = riders.fingerprint();
        riders.step();
        CHECK(riders.ticks() == 1);
        CHECK(riders.fingerprint() != print);
    }
    CHECK(Riders({ground(20, 20)}, 0, 1).count() == 0);
    const auto count = Riders({ground(8, 8)}, 50, 1).count();
    CHECK(count > 0);
    CHECK(count < 50);
}

TEST_CASE("Riders start on level ground, apart, each with room to roll") {
    const auto park = reference_park();
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        const Riders riders(park, 8, seed);
        REQUIRE(riders.count() == 8);
        for (std::size_t i = 0; i < riders.count(); ++i) {
            const auto &board = riders.rider(i).state().board;
            CHECK(board.up().z > 0.999f);
            for (std::size_t other = 0; other < i; ++other)
                CHECK(kinetra::distance(place_of(riders.rider(i)), place_of(riders.rider(other))) >=
                      2 * Riders::room);
        }
    }
}

TEST_CASE("Every kind of part but the floor has a line that starts on level ground") {
    const auto park = reference_park();
    const auto place = park_scene(park);
    const Lines lines(park, place.scene);
    std::set<PartKind> kinds;
    for (const auto &line : lines.lines()) {
        kinds.insert(park.at(line.part).kind);
        CHECK(kinetra::length(line.way) == doctest::Approx(1));
        REQUIRE_FALSE(line.run_ups.empty());
        for (const float run_up : line.run_ups) {
            const auto start = line.at(-line.half_length - run_up, 0);
            CHECK(lines.level(start));
            CHECK_FALSE(line.over(start));
        }
    }
    CHECK(kinds.size() == static_cast<std::size_t>(PartKind::count) - 2);
    CHECK_FALSE(kinds.contains(PartKind::ground));
    CHECK_FALSE(kinds.contains(PartKind::terrain));
}

TEST_CASE("A route goes around what stands in the way, in the places of the park") {
    const Park park{
        ground(20, 20),
        {.kind = PartKind::platform, .sizes = {{Size::length, 2}, {Size::width, 10}, {Size::height, 1}}}};
    REQUIRE(park_problems(park).empty());
    const auto place = park_scene(park);
    const Lines lines(park, place.scene);
    const kinetra::Vec2 from{-6, 0}, to{6, 0};
    CHECK_FALSE(lines.level({1, 0}));
    auto route = lines.route(from, to);
    REQUIRE(route.size() > 1);
    CHECK(kinetra::distance(route.back(), to) < 0.01f);
    float farthest = 0;
    for (const auto corner : route) {
        CHECK(lines.level(corner));
        farthest = std::max(farthest, std::abs(corner.y));
    }
    CHECK(farthest > 5);
    const auto whole = route;
    const auto target = lines.ahead(from, route, 2);
    CHECK(lines.level(target));
    CHECK(kinetra::distance(target, to) < kinetra::distance(from, to) + 1);
    CHECK(kinetra::distance(route.back(), whole.back()) < 0.001f);
}

TEST_CASE("A rider who starts lined up crosses the part and says so") {
    const auto park = small_park();
    const auto place = park_scene(park);
    const Lines lines(park, place.scene);
    const auto line = std::ranges::find_if(lines.lines(), [&](const Line &found) {
        return park[found.part].kind == PartKind::kicker && !found.hop;
    });
    REQUIRE(line != lines.lines().end());
    const auto start = line->at(-line->half_length - 3, 0);
    int turn = 0;
    while (turn < turns - 1 && kinetra::dot(heading(turn), line->way) < 0.99f)
        ++turn;
    Rider rider(place.scene, {.place = start, .turn = turn});
    Plan plan{.line = *line};
    plan.speed = 4;
    Pilot pilot(lines, plan);
    bool over = false;
    for (int tick = 0; tick < 8 * feel::ticks_per_second && !pilot.finished(); ++tick) {
        rider.step(place.scene, pilot.steer(rider));
        over = over || line->over(place_of(rider));
    }
    CHECK(pilot.finished());
    CHECK(over);
    CHECK(line->along(place_of(rider)) > line->half_length);
    CHECK(rider.state().falls == 0);
    for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick)
        rider.step(place.scene, hold_still(rider));
    CHECK(rider.speed() < 0.05f);
}
