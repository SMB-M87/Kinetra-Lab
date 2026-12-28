#include "built_parks.h"
#include "riders_helpers.h"

#include "skatepark/offers.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <random>
#include <ranges>
#include <set>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;

namespace {

Park slope_to_a_platform(float rise, float run) {
    constexpr float level = 6, foot = 1, wide = 10, deep = 3, under = -0.15f;
    const float at_the_foot = rise * foot / (2 * run - foot);
    return {
        {.kind = PartKind::terrain,
         .surface = Surface::grass,
         .grid = {.across = {-run - level, -run, foot - run, 0, 0.2f, deep},
                  .along = {-wide / 2, wide / 2},
                  .heights = {0, 0, at_the_foot, rise, under, under, 0, 0, at_the_foot, rise, under, under}}},
        {.kind = PartKind::platform,
         .place = {deep / 2, 0},
         .sizes = {{Size::length, deep}, {Size::width, wide}, {Size::height, rise}}}};
}

Park slope_behind_a_platform() {
    constexpr float height = 1.2f, wide = 10, end = 0.75f, level = 8, foot = 3, under = -0.15f, wall = 7;
    constexpr float bend = 0.2f, bent = 1, slope = 0.33f, drop = slope * bent / 2;
    constexpr float bottom = end + height / slope + bent;
    Park park{{.kind = PartKind::terrain,
               .surface = Surface::grass,
               .grid = {.across = {-end - level, -end, bend - end, end - bend, end, end + bent, bottom - bent,
                                   bottom, bottom + foot},
                        .along = {-wide / 2, wide / 2},
                        .heights = {height, height, under, under, height, height - drop, drop, 0, 0}}},
              {.kind = PartKind::platform,
               .sizes = {{Size::length, 2 * end}, {Size::width, wide}, {Size::height, height}}},
              {.kind = PartKind::platform,
               .place = {-end - (1 + wall) / 2, 0},
               .sizes = {{Size::length, wall}, {Size::width, 1}, {Size::height, height + 1}}}};
    auto &heights = park.front().grid.heights;
    const auto profile = heights;
    heights.insert(heights.end(), profile.begin(), profile.end());
    return park;
}

void rides_a_minute_without_a_restart(const Park &park, std::uint32_t seed) {
    REQUIRE(park_problems(park).empty());
    Riders riders(park, 1, seed);
    REQUIRE(riders.count() == 1);
    for (int tick = 0; tick < 60 * feel::ticks_per_second; ++tick) {
        riders.step();
        REQUIRE_FALSE(riders.controls(0).restart);
    }
}

Park one_way_over_a_bank() {
    constexpr float wide = 8;
    return {
        ground(28, wide),
        {.kind = PartKind::bank, .sizes = {{Size::length, 3}, {Size::width, wide}, {Size::height, 0.9f}}}};
}

Park turned(Park park, int turn) {
    for (auto &part : park) {
        part.place = heading(turn) * part.place.x + kinetra::perpendicular(heading(turn)) * part.place.y;
        part.turn = (part.turn + turn) % turns;
    }
    return park;
}

}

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
    const Lines lines(park, place);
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
    const Lines lines(park, place);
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

TEST_CASE("The ways straight on lead ahead or behind, two to five metres, with nothing in between") {
    const Park park{
        ground(20, 20),
        {.kind = PartKind::platform, .sizes = {{Size::length, 2}, {Size::width, 10}, {Size::height, 1}}}};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const kinetra::Vec2 from{-4, 0}, way{1, 0};
    const auto goals = lines.straight_on(from, way);
    REQUIRE_FALSE(goals.empty());
    for (const auto goal : goals) {
        CAPTURE(goal.x);
        CAPTURE(goal.y);
        const float far = kinetra::distance(from, goal);
        CHECK(far >= 1.9f);
        CHECK(far <= 5);
        CHECK(std::abs(kinetra::dot(goal - from, way)) >= 0.7f * far);
        CHECK(lines.level(goal));
        CHECK(goal.x < -1);
    }
    const auto behind = [from](kinetra::Vec2 goal) { return goal.x < from.x; };
    CHECK(std::ranges::any_of(goals, behind));
    CHECK_FALSE(std::ranges::all_of(goals, behind));
    CHECK(lines.straight_on({-1.2f, 0}, way).empty());
}

TEST_CASE("The ways straight on are the same for a rider who faces the other way") {
    const Lines lines(small_park(), park_scene(small_park()));
    int ways = 0;
    for (const int turn : {0, 1, 3})
        for (const kinetra::Vec2 from : {kinetra::Vec2{0, 0}, {-10, 7}, {9, -6}, {2, 8}}) {
            CAPTURE(turn);
            CAPTURE(from.x);
            const auto goals = lines.straight_on(from, heading(turn));
            CHECK(goals == lines.straight_on(from, heading(turn) * -1.f));
            ways += static_cast<int>(goals.size());
        }
    CHECK(ways > 0);
}

TEST_CASE("No way straight on leads over the grass between two floors") {
    auto left = ground(12, 8), right = ground(12, 8);
    left.place = {-6.5f, 0};
    right.place = {6.5f, 0};
    const Park park{left, right};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE(lines.level({2, 0}));
    for (const float side : {-1.f, 1.f}) {
        const kinetra::Vec2 from{2 * side, 0};
        const auto goals = lines.straight_on(from, heading(0));
        CAPTURE(side);
        REQUIRE_FALSE(goals.empty());
        for (const auto goal : goals)
            CHECK(goal.x * side > 2);
    }
}

TEST_CASE("On a floor 3 m wide the ways straight on lead along it, and none leads across") {
    const Park park{ground(20, 3)};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE(lines.level({0, 0}));
    CHECK_FALSE(lines.straight_on({0, 0}, heading(0)).empty());
    CHECK(lines.straight_on({0, 0}, heading(turns / 4)).empty());
}

TEST_CASE("A rider who starts lined up crosses the part and says so") {
    const auto park = small_park();
    const auto place = park_scene(park);
    const Lines lines(park, place);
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

TEST_CASE("A rider who stands at a run-up and points across the line soon rides the part" *
          doctest::test_suite("long")) {
    const Park park{ground(10, 14),
                    {.kind = PartKind::speed_bump,
                     .sizes = {{Size::length, 1},
                               {Size::width, 12},
                               {Size::height, 0.1f},
                               {Size::radius, 1},
                               {Size::crest_radius, 0.1f}}}};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE_FALSE(lines.lines().empty());
    constexpr std::uint32_t runs = 16;
    int rode = 0;
    for (std::uint32_t seed = 1; seed <= runs; ++seed) {
        CAPTURE(seed);
        Riders riders(park, 1, seed);
        REQUIRE(riders.count() == 1);
        const auto start = place_of(riders.rider(0));
        const auto forward = riders.rider(0).state().board.forward();
        for (const auto &line : lines.lines())
            REQUIRE(std::abs(kinetra::dot(kinetra::Vec2{forward.x, forward.y}, line.way)) < 0.1f);
        REQUIRE(std::ranges::any_of(lines.lines(), [start](const Line &line) {
            const float behind = -line.along(start) - line.half_length;
            return behind > 1 && behind < line.run_ups.back() + 1 &&
                   std::abs(line.aside(start)) < line.half_width;
        }));
        for (int tick = 0; tick < 4 * feel::ticks_per_second && riders.rides(0)[1] == 0; ++tick)
            riders.step();
        rode += riders.rides(0)[1] > 0 ? 1 : 0;
    }
    MESSAGE(rode << " of " << runs << " riders rode the part within 4 s");
    CHECK(rode >= 6);
}

TEST_CASE("A rider alone rides the only part within 20 s, wherever the rider starts" *
          doctest::test_suite("long")) {
    const auto park = bump_aslant(12);
    REQUIRE(park_problems(park).empty());
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        Riders riders(park, 1, seed);
        REQUIRE(riders.count() == 1);
        for (int tick = 0; tick < 20 * feel::ticks_per_second && riders.rides(0)[1] == 0; ++tick)
            riders.step();
        CHECK(riders.rides(0)[1] > 0);
    }
}

TEST_CASE("A rider pops before the front wheels are at the edge, with time left for the push to build up" *
          doctest::test_suite("long")) {
    const auto park = one_pad();
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE_FALSE(lines.lines().empty());
    constexpr float front_wheels =
        kinetra::RollingSettings{}.wheelbase / 2 + kinetra::RollingSettings{}.wheel_radius;
    constexpr float builds_up = feel::pop_speed / feel::pop_acceleration;
    int pops = 0;
    for (const std::uint32_t seed : {1u, 2u}) {
        CAPTURE(seed);
        Riders riders(park, 2, seed);
        REQUIRE(riders.count() == 2);
        std::vector<bool> crouched(riders.count());
        for (int tick = 0; tick < 12 * feel::ticks_per_second; ++tick) {
            std::vector<Rider> before;
            for (std::size_t i = 0; i < riders.count(); ++i)
                before.push_back(riders.rider(i));
            riders.step();
            for (std::size_t i = 0; i < riders.count(); ++i) {
                const bool pops_now = crouched[i] && !riders.controls(i).pop;
                crouched[i] = riders.controls(i).pop;
                if (!pops_now)
                    continue;
                const auto place = place_of(before[i]);
                const auto velocity = before[i].state().board.velocity;
                const float speed = before[i].speed();
                const auto line = std::ranges::max_element(lines.lines(), {}, [velocity](const Line &found) {
                    return kinetra::dot({velocity.x, velocity.y}, found.way);
                });
                ++pops;
                CAPTURE(tick);
                CAPTURE(i);
                CAPTURE(speed);
                CHECK(-line->along(place) - line->half_length - front_wheels >=
                      speed * (builds_up - 2 * feel::tick_seconds));
            }
        }
    }
    CHECK(pops >= 4);
}

TEST_CASE("A rolling rider stays within half the spare room of the ride that is booked" *
          doctest::test_suite("long")) {
    const auto park = one_pad();
    REQUIRE(park_problems(park).empty());
    int rolls = 0;
    for (const std::uint32_t seed : {1u, 2u}) {
        CAPTURE(seed);
        Riders riders(park, 2, seed);
        REQUIRE(riders.count() == 2);
        for (int tick = 0; tick < 8 * feel::ticks_per_second; ++tick) {
            riders.step();
            const double now = static_cast<double>(riders.ticks()) / feel::ticks_per_second;
            for (std::size_t i = 0; i < riders.count(); ++i) {
                const auto here = place_of(riders.rider(i));
                float off = std::numeric_limits<float>::max();
                bool rolling = false;
                for (const auto &stretch : riders.booked(i))
                    if (stretch.start <= now && now <= stretch.end) {
                        off = std::min(off, kinetra::distance(here, kinetra::position_at(stretch, now)));
                        rolling = rolling || stretch.from != stretch.to;
                    }
                if (!rolling)
                    continue;
                ++rolls;
                CAPTURE(tick);
                CAPTURE(i);
                CHECK(off <= Riders::spare_room / 2 + 0.001f);
            }
        }
    }
    CHECK(rolls > feel::ticks_per_second);
}

TEST_CASE("A rider who cannot stop straight behind the part rides it all the same and stops beside it" *
          doctest::test_suite("long")) {
    const auto park = one_pad();
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const float half = park[1].sizes[Size::width] / 2;
    const auto on_the_pad = [half](kinetra::Vec2 place) {
        return std::max(std::abs(place.x), std::abs(place.y)) <= half;
    };
    int beside = 0;
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        Riders riders(park, 6, seed);
        REQUIRE(riders.count() > 3);
        std::vector<bool> going_over(riders.count());
        for (int tick = 0; tick < 7 * feel::ticks_per_second; ++tick) {
            riders.step();
            const double now = static_cast<double>(riders.ticks()) / feel::ticks_per_second;
            for (std::size_t i = 0; i < riders.count(); ++i) {
                const bool went_over = going_over[i];
                going_over[i] = std::ranges::any_of(riders.booked(i), [&](const auto &stretch) {
                    return stretch.start > now && on_the_pad(stretch.to);
                });
                const auto rest = riders.booked(i).back().to;
                if (went_over || !going_over[i] || std::min(std::abs(rest.x), std::abs(rest.y)) < half + 1.5f)
                    continue;
                ++beside;
                CAPTURE(tick);
                CAPTURE(i);
                CHECK(lines.level(rest));
                for (std::size_t other = 0; other < riders.count(); ++other)
                    if (other != i)
                        CHECK(kinetra::distance(rest, riders.booked(other).back().to) >=
                              2 * Riders::room + Riders::spare_room);
            }
        }
    }
    CHECK(beside > 0);
}

TEST_CASE("Whoever has not ridden the only part yet goes first: each of seven riders rides it within 30 s" *
          doctest::test_suite("long")) {
    const auto park = bump_aslant(18);
    REQUIRE(park_problems(park).empty());
    for (const std::uint32_t seed : {1u, 2u}) {
        CAPTURE(seed);
        Riders riders(park, 8, seed);
        REQUIRE(riders.count() == 7);
        const auto still_to_ride = [&riders] {
            int riders_left = 0;
            for (std::size_t i = 0; i < riders.count(); ++i)
                riders_left += riders.rides(i)[1] == 0 ? 1 : 0;
            return riders_left;
        };
        for (int tick = 0; tick < 30 * feel::ticks_per_second && still_to_ride() > 0; ++tick)
            riders.step();
        CHECK(still_to_ride() == 0);
    }
}

TEST_CASE("A line is uphill when its run-up climbs more than 0.2 m for each metre") {
    const auto uphill_lines = [](const Park &park, const Lines &lines, PartKind kind) {
        std::pair<int, int> uphill_of_all{};
        for (const auto &line : lines.lines())
            if (park[line.part].kind == kind) {
                uphill_of_all.first += line.uphill ? 1 : 0;
                ++uphill_of_all.second;
            }
        return uphill_of_all;
    };
    const auto park = reference_park();
    const Lines lines(park, park_scene(park));
    CHECK(uphill_lines(park, lines, PartKind::bowl) == std::pair{4, 4});
    for (const auto kind : {PartKind::kicker, PartKind::ledge, PartKind::speed_bump}) {
        CAPTURE(name(kind));
        const auto [uphill, all] = uphill_lines(park, lines, kind);
        CHECK(uphill == 0);
        CHECK(all > 0);
    }
    const auto before_the_platform = [&uphill_lines](const Park &small) {
        REQUIRE(park_problems(small).empty());
        return uphill_lines(small, Lines(small, park_scene(small)), PartKind::platform);
    };
    const auto steep = slope_to_a_platform(0.6f, 2.5f);
    CHECK(before_the_platform(steep) == std::pair{1, 1});
    CHECK(before_the_platform(slope_to_a_platform(0.6f, 5.5f)) == std::pair{0, 1});
    CHECK(before_the_platform({ground(20, 20), steep[1]}) == std::pair{0, 4});
}

TEST_CASE("A plan with a route and a line rides the route around a wall first and then crosses the line") {
    const Park park{
        ground(26, 18),
        {.kind = PartKind::kicker,
         .surface = Surface::wood,
         .place = {6, 0},
         .sizes = {{Size::length, 3}, {Size::width, 3}, {Size::height, 0.4f}, {Size::crest, 1.5f}}},
        {.kind = PartKind::platform,
         .place = {-2, 0},
         .sizes = {{Size::length, 1}, {Size::width, 8}, {Size::height, 1}}}};
    REQUIRE(park_problems(park).empty());
    const auto place = park_scene(park);
    const Lines lines(park, place);
    const auto line = std::ranges::find_if(lines.lines(), [&](const Line &found) {
        return park[found.part].kind == PartKind::kicker && kinetra::dot(heading(0), found.way) > 0.99f;
    });
    REQUIRE(line != lines.lines().end());
    const kinetra::Vec2 behind_the_wall{-7, 0}, run_up = line->at(-line->half_length - 2, 0);
    const Plan plan{.line = *line, .speed = 3, .seconds = 12, .route = lines.route(behind_the_wall, run_up)};
    REQUIRE(plan.route.size() > 1);
    CHECK(plan.in_one_go());
    CHECK_FALSE(plan.leg());
    Rider rider(place.scene, {.place = behind_the_wall});
    Pilot pilot(lines, plan);
    float aside = 0, from_the_run_up = std::numeric_limits<float>::max();
    bool over = false;
    for (int tick = 0; tick < 20 * feel::ticks_per_second && !pilot.finished(); ++tick) {
        rider.step(place.scene, pilot.steer(rider));
        over = over || line->over(place_of(rider));
        aside = std::max(aside, std::abs(place_of(rider).y));
        from_the_run_up = std::min(from_the_run_up, kinetra::distance(place_of(rider), run_up));
    }
    CHECK(pilot.finished());
    CHECK(aside > park[2].sizes[Size::width] / 2);
    CHECK(from_the_run_up < 1);
    CHECK(over);
    CHECK(line->along(place_of(rider)) > line->half_length);
    CHECK(rider.state().falls == 0);
}

TEST_CASE("A plan with a line and no route crosses at once, from wherever the rider stands behind the part") {
    const auto park = small_park();
    const auto place = park_scene(park);
    const Lines lines(park, place);
    const auto line = std::ranges::find_if(lines.lines(), [&](const Line &found) {
        return park[found.part].kind == PartKind::kicker && !found.hop;
    });
    REQUIRE(line != lines.lines().end());
    REQUIRE(kinetra::dot(heading(0), line->way) > 0.99f);
    for (const float behind : {2.f, 3.f, 4.f}) {
        CAPTURE(behind);
        Rider rider(place.scene, {.place = line->at(-line->half_length - behind, 0)});
        const Plan plan{.line = *line, .speed = 4};
        CHECK_FALSE(plan.in_one_go());
        Pilot pilot(lines, plan);
        CHECK(pilot.steer(rider).direction.y == 1);
        bool over = false;
        for (int tick = 0; tick < 4 * feel::ticks_per_second && !over && !pilot.finished(); ++tick) {
            rider.step(place.scene, pilot.steer(rider));
            over = line->over(place_of(rider));
        }
        CHECK(over);
        CHECK_FALSE(pilot.finished());
    }
}

TEST_CASE(
    "Over a part at the top of a climb the pilot is done 2.5 s after the crossing began, else after 7 s") {
    const Park park{
        ground(24, 8),
        {.kind = PartKind::kicker,
         .sizes = {{Size::length, 10}, {Size::width, 3}, {Size::height, 0.1f}, {Size::crest, 5}}}};
    REQUIRE(park_problems(park).empty());
    const auto place = park_scene(park);
    const Lines lines(park, place);
    const auto found = std::ranges::find_if(
        lines.lines(), [](const Line &line) { return kinetra::dot(heading(0), line.way) > 0.99f; });
    REQUIRE(found != lines.lines().end());
    REQUIRE_FALSE(found->uphill);
    for (const bool uphill : {false, true})
        for (const float behind : {1.f, 4.f}) {
            CAPTURE(uphill);
            CAPTURE(behind);
            Line line = *found;
            line.uphill = uphill;
            Rider rider(place.scene, {.place = line.at(-line.half_length - behind, 0)});
            Pilot pilot(lines, {.line = line, .speed = 1.2f});
            float seconds = 0, over_after = 0;
            while (seconds < 9 && !pilot.finished()) {
                rider.step(place.scene, pilot.steer(rider));
                seconds += feel::tick_seconds;
                if (over_after == 0 && line.over(place_of(rider)))
                    over_after = seconds;
            }
            CHECK(over_after > 0);
            CHECK(line.over(place_of(rider)));
            CHECK(seconds == doctest::Approx(std::max(uphill ? 2.5f : 7.f, over_after)).epsilon(0.02));
        }
}

TEST_CASE("A rider alone rides a part whose only run-up is a slope where nobody can stand, within 40 s" *
          doctest::test_suite("long")) {
    const auto park = slope_to_a_platform(4, 12.5f);
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE(lines.lines().size() == 1);
    REQUIRE(lines.lines().front().uphill);
    for (std::uint32_t seed = 1; seed <= 10; ++seed) {
        CAPTURE(seed);
        Riders riders(park, 1, seed);
        REQUIRE(riders.count() == 1);
        for (int tick = 0; tick < 40 * feel::ticks_per_second && riders.rides(0)[1] == 0; ++tick)
            riders.step();
        CHECK(riders.rides(0)[1] > 0);
    }
}

TEST_CASE("A run-up climbs as much whichever way the park is turned") {
    for (int turn = 0; turn < turns; ++turn) {
        CAPTURE(turn);
        for (const bool climbs : {true, false}) {
            CAPTURE(climbs);
            const auto park = turned(slope_to_a_platform(0.6f, climbs ? 2.5f : 5.5f), turn);
            REQUIRE(park_problems(park).empty());
            const Lines lines(park, park_scene(park));
            REQUIRE(lines.lines().size() == 1);
            const auto &line = lines.lines().front();
            CHECK(kinetra::dot(line.way, heading(turn)) > 0.99f);
            CHECK(line.uphill == climbs);
        }
    }
}

TEST_CASE("A plan in one go that runs out of time on its way to the run-up ends there, without a crossing") {
    const auto park = small_park();
    const auto place = park_scene(park);
    const Lines lines(park, place);
    const auto line = std::ranges::find_if(lines.lines(), [&](const Line &found) {
        return park[found.part].kind == PartKind::kicker && kinetra::dot(heading(0), found.way) > 0.99f;
    });
    REQUIRE(line != lines.lines().end());
    const kinetra::Vec2 far_behind = line->at(-line->half_length - 6, 0),
                        run_up = line->at(-line->half_length - 1, 0);
    const Plan plan{.line = *line, .speed = 2, .seconds = 1, .route = lines.route(far_behind, run_up)};
    REQUIRE(plan.in_one_go());
    Rider rider(place.scene, {.place = far_behind});
    Pilot pilot(lines, plan);
    float seconds = 0;
    bool over = false;
    while (seconds < 10 && !pilot.finished()) {
        rider.step(place.scene, pilot.steer(rider));
        seconds += feel::tick_seconds;
        over = over || line->over(place_of(rider));
    }
    CHECK(pilot.finished());
    CHECK_FALSE(over);
    CHECK(seconds == doctest::Approx(plan.seconds).epsilon(0.05));
}

TEST_CASE("Riders are booked at every tick, rolling or resting, and no two bookings come too close" *
          doctest::test_suite("long")) {
    for (const auto &park : {reference_park(), bump_aslant(18)}) {
        CAPTURE(park.size());
        Riders riders(park, 8, 1);
        REQUIRE(riders.count() >= 7);
        const auto booked_at = [&riders](std::size_t rider, double when) {
            std::vector<kinetra::Vec2> places;
            for (const auto &stretch : riders.booked(rider))
                if (stretch.start <= when && when <= stretch.end)
                    places.push_back(kinetra::position_at(stretch, when));
            return places;
        };
        float farthest = 0, nearest = std::numeric_limits<float>::max();
        int not_booked = 0;
        for (int tick = 0; tick < 30 * feel::ticks_per_second; ++tick) {
            riders.step();
            const double now = static_cast<double>(riders.ticks()) / feel::ticks_per_second;
            for (std::size_t i = 0; i < riders.count(); ++i) {
                const auto places = booked_at(i, now);
                if (places.empty()) {
                    ++not_booked;
                    continue;
                }
                const auto here = place_of(riders.rider(i));
                farthest =
                    std::max(farthest, std::ranges::min(places | std::views::transform([here](auto place) {
                                                            return kinetra::distance(here, place);
                                                        })));
            }
            if (tick % (feel::ticks_per_second / 2) != 0)
                continue;
            for (int ahead = 0; ahead < 150; ++ahead) {
                const double then = now + 0.1 * ahead;
                std::vector<std::vector<kinetra::Vec2>> places;
                for (std::size_t i = 0; i < riders.count(); ++i) {
                    places.push_back(booked_at(i, then));
                    not_booked += places.back().empty() ? 1 : 0;
                    for (std::size_t other = 0; other < i; ++other)
                        for (const auto mine : places[i])
                            for (const auto theirs : places[other])
                                nearest = std::min(nearest, kinetra::distance(mine, theirs));
                }
            }
        }
        CHECK(not_booked == 0);
        CHECK(farthest <= Riders::spare_room / 2 + 0.001f);
        CHECK(nearest >= 2 * Riders::room + Riders::spare_room - 0.001f);
    }
}

TEST_CASE("Riders who get in each other's way still ride only what a player could with the same controls" *
          doctest::test_suite("long")) {
    for (const auto &park : {reference_park(), bump_aslant(18)}) {
        CAPTURE(park.size());
        const auto whole = park_scene(park);
        Riders riders(park, 8, 1);
        REQUIRE(riders.count() >= 7);
        std::vector<Rider> players;
        for (std::size_t i = 0; i < riders.count(); ++i)
            players.push_back(riders.rider(i));
        for (int tick = 0; tick < 30 * feel::ticks_per_second; ++tick) {
            riders.step();
            for (std::size_t i = 0; i < players.size(); ++i) {
                players[i].step(whole.scene, riders.controls(i));
                CAPTURE(tick);
                CAPTURE(i);
                REQUIRE(players[i].state().fingerprint() == riders.rider(i).state().fingerprint());
            }
        }
    }
}

TEST_CASE("Riders ask for no more than a player's keys, buttons and stick can give") {
    const Park park{ground(12, 12)};
    Riders riders(park, 8, 2);
    REQUIRE(riders.count() > 0);
    std::vector<bool> restarted(riders.count());
    const auto a_stick_reaches = [](float share) { return std::isfinite(share) && std::abs(share) <= 1; };
    for (int tick = 0; tick < 8 * feel::ticks_per_second; ++tick) {
        riders.step();
        for (std::size_t i = 0; i < riders.count(); ++i) {
            const auto &controls = riders.controls(i);
            REQUIRE(a_stick_reaches(controls.direction.x));
            REQUIRE(a_stick_reaches(controls.direction.y));
            REQUIRE_FALSE((controls.restart && restarted[i]));
            restarted[i] = controls.restart;
        }
    }
}

TEST_CASE("A part counts as ridden once the rider has been over it, not before") {
    const auto park = small_park();
    Riders riders(park, 3, 1);
    REQUIRE(riders.count() == 3);
    std::vector<std::set<std::size_t>> been(riders.count());
    std::uint32_t rides = 0;
    for (int tick = 0; tick < 12 * feel::ticks_per_second; ++tick) {
        riders.step();
        for (std::size_t i = 0; i < riders.count(); ++i) {
            const auto here = place_of(riders.rider(i));
            for (std::size_t part = 1; part < park.size(); ++part) {
                const auto box = park_extent({park[part]});
                if (here.x >= box.min.x && here.y >= box.min.y && here.x <= box.max.x && here.y <= box.max.y)
                    been[i].insert(part);
                CAPTURE(tick);
                CAPTURE(i);
                CAPTURE(name(park[part].kind));
                if (riders.rides(i)[part] > 0)
                    REQUIRE(been[i].contains(part));
                rides += riders.rides(i)[part];
            }
        }
    }
    CHECK(rides > 0);
}

TEST_CASE("Riders start where they can stand still, also between parts nobody drew") {
    const auto park = random_park(141, 12, 30);
    REQUIRE(park_problems(park).empty());
    const Riders riders(park, 8, 141);
    REQUIRE(riders.count() > 4);
    for (std::size_t i = 0; i < riders.count(); ++i) {
        CAPTURE(i);
        Rider rider = riders.rider(i);
        const auto start = place_of(rider);
        for (int tick = 0; tick < feel::ticks_per_second; ++tick)
            rider.step(riders.scene(), hold_still(rider));
        CHECK(kinetra::distance(place_of(rider), start) < 0.1f);
        for (const auto &wheel : rider.state().board.wheels) {
            REQUIRE(wheel);
            CHECK(wheel->normal.z > 0.97f);
        }
    }
}

TEST_CASE("Two separate floors both get riders, and a scrap of floor beside them gets none") {
    auto left = ground(16, 16), right = ground(16, 16), scrap = ground(4, 4);
    left.place = {-12, 0};
    right.place = {12, 0};
    scrap.place = {0, 14};
    const Park park{left, right, scrap};
    REQUIRE(park_problems(park).empty());
    const Riders riders(park, 16, 1);
    int on_left = 0, on_right = 0;
    for (std::size_t i = 0; i < riders.count(); ++i) {
        const auto place = place_of(riders.rider(i));
        CHECK(place.y < 9);
        ++(place.x < 0 ? on_left : on_right);
    }
    CHECK(on_left > 2);
    CHECK(on_right > 2);
}

Part offered(PartKind kind, kinetra::Vec2 place, int turn = 0) {
    Part part = *std::ranges::find(parts_on_offer(), kind, &Part::kind);
    part.place = place;
    part.turn = turn;
    return part;
}

TEST_CASE("A park with too little level ground for a rider has none, whatever stands in it") {
    std::vector<Park> parks;
    for (const float width : {1.6f, 1.7f, 1.8f})
        parks.push_back({ground(24, width),
                         {.kind = PartKind::pad,
                          .sizes = {{Size::length, 1}, {Size::width, 0.5f}, {Size::height, 0.25f}}}});
    parks.push_back({offered(PartKind::stairs, {0.5f, 3.5f}, 7), offered(PartKind::kicker, {-4.5f, -2}, 1)});
    for (std::size_t i = 0; i < parks.size(); ++i) {
        CAPTURE(i);
        REQUIRE(park_problems(parks[i]).empty());
        Riders riders(parks[i], 8, 1);
        CHECK(riders.count() == 0);
        riders.step();
    }
}

TEST_CASE("A line keeps to the floor beside its part, also when the next floor is close") {
    auto next = ground(12, 10);
    next.place = {-12.6f, 0};
    for (const float along : {2.f, 1.5f, 1.f}) {
        CAPTURE(along);
        const Park park{ground(12, 10), next, offered(PartKind::kicker, {along, 0})};
        REQUIRE(park_problems(park).empty());
        const Lines lines(park, park_scene(park));
        const auto own = lines.region({4.5f, 3});
        REQUIRE(own);
        REQUIRE(own != lines.region(next.place));
        REQUIRE_FALSE(lines.lines().empty());
        for (const auto &line : lines.lines()) {
            CAPTURE(line.number);
            CHECK(line.region == *own);
            for (const float run_up : line.run_ups)
                CHECK(lines.region(line.at(-line.half_length - run_up, 0)) == own);
        }
    }
}

TEST_CASE("A route leads across the largest floor, and none leads to another floor") {
    auto small = ground(8, 8);
    small.place = {0, 60};
    const Park park{ground(100, 100), small};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const kinetra::Vec2 from{-47, -47};
    for (const kinetra::Vec2 to : {kinetra::Vec2{-12, -47}, {47, -47}, {47, 47}}) {
        CAPTURE(to.x);
        CAPTURE(to.y);
        const auto route = lines.route(from, to);
        REQUIRE_FALSE(route.empty());
        CHECK(kinetra::distance(route.back(), to) < 0.01f);
    }
    CHECK(lines.route(from, small.place).empty());
}

TEST_CASE("A slope larger than the floor beside it does not keep the riders from that floor") {
    auto floor = ground(9, 9);
    floor.place = {30, 0};
    const Part slope{.kind = PartKind::terrain,
                     .grid = {.across = {-15, 0, 15},
                              .along = {-15, 0, 15},
                              .heights = {1, 0.5f, 0, 1, 0.5f, 0, 1, 0.5f, 0}}};
    const Park alone{floor}, both{slope, floor};
    REQUIRE(park_problems(both).empty());
    CHECK(Riders(alone, 8, 1).count() > 0);
    const Riders riders(both, 8, 1);
    CHECK(riders.count() > 0);
    for (std::size_t i = 0; i < riders.count(); ++i)
        CHECK(kinetra::distance(place_of(riders.rider(i)), floor.place) < 7);
}

TEST_CASE("Riders do not come to rest at the edge of a floor, where no way leads on") {
    constexpr float half = 4;
    for (const std::uint32_t seed : {4u, 12u}) {
        CAPTURE(seed);
        Riders riders({ground(2 * half, 2 * half)}, 8, seed);
        REQUIRE(riders.count() == 2);
        int rests = 0;
        std::vector<int> still(riders.count());
        for (int tick = 0; tick < 8 * feel::ticks_per_second; ++tick) {
            riders.step();
            for (std::size_t i = 0; i < riders.count(); ++i) {
                still[i] = riders.rider(i).speed() < 0.05f ? still[i] + 1 : 0;
                if (still[i] != feel::ticks_per_second / 2)
                    continue;
                ++rests;
                const auto place = place_of(riders.rider(i));
                CAPTURE(tick);
                CHECK(std::max(std::abs(place.x), std::abs(place.y)) < half - 0.6f);
            }
        }
        CHECK(rests > 0);
    }
}

TEST_CASE("A rider comes to rest where a way leads on: on level ground, or facing a line" *
          doctest::test_suite("long")) {
    const auto park = bump_aslant(12);
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    int rests = 0;
    for (const std::uint32_t seed :
         {1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u, 19u, 20u}) {
        CAPTURE(seed);
        Riders riders(park, 3, seed);
        REQUIRE(riders.count() == 3);
        std::vector<int> still(riders.count());
        for (int tick = 0; tick < 30 * feel::ticks_per_second; ++tick) {
            riders.step();
            const double now = static_cast<double>(riders.ticks()) / feel::ticks_per_second;
            for (std::size_t i = 0; i < riders.count(); ++i) {
                still[i] = riders.rider(i).speed() < 0.05f ? still[i] + 1 : 0;
                if (still[i] != feel::ticks_per_second / 2 || riders.booked(i).back().start > now)
                    continue;
                ++rests;
                const auto place = place_of(riders.rider(i));
                const auto forward = riders.rider(i).state().board.forward();
                CAPTURE(tick);
                CAPTURE(i);
                const bool faces_a_line = std::ranges::any_of(lines.lines(), [&](const Line &line) {
                    const float behind = -line.along(place) - line.half_length;
                    return behind > 0.75f && behind < line.run_ups.back() + 1.05f &&
                           std::abs(line.aside(place)) < line.half_width + behind / 3 &&
                           std::abs(kinetra::dot(line.way, {forward.x, forward.y})) > 0.89f;
                });
                CHECK((lines.level(place) || faces_a_line));
            }
        }
    }
    CHECK(rests > 0);
}

TEST_CASE("The others' controls give a player the same ride in the whole park, trees and houses included") {
    const auto park = small_park();
    const auto whole = park_scene(park);
    REQUIRE_FALSE(whole.around.empty());
    Riders riders(park, 2, 11);
    REQUIRE(riders.count() == 2);
    std::vector<Rider> players;
    for (std::size_t i = 0; i < riders.count(); ++i)
        players.push_back(riders.rider(i));
    const auto rode_a_part = [&] {
        return riders.rides(0)[1] + riders.rides(0)[2] + riders.rides(1)[1] + riders.rides(1)[2] > 0;
    };
    int after = 0;
    for (int tick = 0; tick < 20 * feel::ticks_per_second && after < feel::ticks_per_second; ++tick) {
        riders.step();
        for (std::size_t i = 0; i < players.size(); ++i) {
            players[i].step(whole.scene, riders.controls(i));
            CAPTURE(tick);
            CAPTURE(i);
            REQUIRE(players[i].state().fingerprint() == riders.rider(i).state().fingerprint());
        }
        after += rode_a_part() ? 1 : 0;
    }
    CHECK(rode_a_part());
}

TEST_CASE(
    "A rider who rolls over a part on the way to its run-up has not ridden it, only one who comes back" *
    doctest::test_suite("long")) {
    const auto park = slope_behind_a_platform();
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE(lines.lines().size() == 1);
    const auto &line = lines.lines().front();
    REQUIRE(line.uphill);
    REQUIRE(line.part == 1);
    REQUIRE(kinetra::dot(line.way, heading(0)) < -0.99f);
    const auto run_up = line.at(-line.half_length - line.run_ups.front(), 0);
    REQUIRE_FALSE(lines.route({-5, 3}, run_up).empty());
    std::uint32_t rides = 0;
    int on_the_way = 0;
    for (const std::uint32_t seed : {1u, 4u}) {
        CAPTURE(seed);
        Riders riders(park, 1, seed);
        REQUIRE(riders.count() == 1);
        std::uint32_t came_back = 0;
        float before = line.along(place_of(riders.rider(0)));
        for (int tick = 0; tick < 30 * feel::ticks_per_second; ++tick) {
            riders.step();
            const float now = line.along(place_of(riders.rider(0)));
            came_back += before < -line.half_length && now >= -line.half_length ? 1 : 0;
            on_the_way += before > line.half_length && now <= line.half_length ? 1 : 0;
            before = now;
            CAPTURE(tick);
            REQUIRE(riders.rides(0)[1] <= came_back);
        }
        rides += riders.rides(0)[1];
    }
    CHECK(on_the_way > 0);
    CHECK(rides > 0);
}

TEST_CASE("A rider whose ride ends on a floor without a line to any part comes back and rides on" *
          doctest::test_suite("long")) {
    const auto park = one_way_over_a_bank();
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const kinetra::Vec2 before_the_bank{8, 0}, behind_it{-8, 0};
    REQUIRE(lines.any_from(before_the_bank));
    REQUIRE(lines.level(behind_it));
    REQUIRE_FALSE(lines.any_from(behind_it));
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        Watch watch(park, 1, seed);
        REQUIRE(watch.riders.count() == 1);
        REQUIRE(lines.any_from(place_of(watch.riders.rider(0))));
        watch.go(60);
        CHECK(parts_ridden(watch, 0) >= 5);
        watch.check_ride();
    }
}

TEST_CASE("Riders on a floor that never had a line do not restart to look for one") {
    const Park park{ground(12, 12)};
    Riders riders(park, 2, 1);
    REQUIRE(riders.count() == 2);
    for (int tick = 0; tick < 10 * feel::ticks_per_second; ++tick) {
        riders.step();
        for (std::size_t rider = 0; rider < riders.count(); ++rider)
            REQUIRE_FALSE(riders.controls(rider).restart);
    }
}

TEST_CASE("A rider who only crosses a floor without a line does not restart there" *
          doctest::test_suite("long")) {
    const Park park{
        ground(30, 6),
        {.kind = PartKind::pad, .sizes = {{Size::length, 9}, {Size::width, 6}, {Size::height, 0.25f}}}};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    REQUIRE(lines.level({0, 0}));
    REQUIRE_FALSE(lines.any_from({0, 0}));
    for (std::uint32_t seed = 1; seed <= 4; ++seed) {
        CAPTURE(seed);
        Riders riders(park, 1, seed);
        REQUIRE(riders.count() == 1);
        for (int tick = 0; tick < 30 * feel::ticks_per_second; ++tick) {
            riders.step();
            REQUIRE_FALSE(riders.controls(0).restart);
        }
        CHECK(riders.rides(0)[1] >= 3);
    }
}

TEST_CASE("A rider who stops in a gap without a line, before a pad to ride, does not restart" *
          doctest::test_suite("long")) {
    constexpr float wide = 4, high = 0.4f, narrow = 0.5f, gap = 2.5f, length = 2;
    const Park park{
        ground(24, wide),
        {.kind = PartKind::pad, .sizes = {{Size::length, narrow}, {Size::width, wide}, {Size::height, high}}},
        {.kind = PartKind::pad,
         .place = {narrow / 2 + gap + length / 2, 0},
         .sizes = {{Size::length, length}, {Size::width, wide}, {Size::height, high}}}};
    const Lines lines(park, park_scene(park));
    const kinetra::Vec2 in_the_gap{(narrow + gap) / 2, 0};
    REQUIRE(lines.level(in_the_gap));
    REQUIRE_FALSE(lines.any_from(in_the_gap));
    rides_a_minute_without_a_restart(park, 4);
}

TEST_CASE("A rider whose ride still ends on a floor with a line does not restart on the way there" *
          doctest::test_suite("long")) {
    using enum PartKind;
    rides_a_minute_without_a_restart(
        Site().floor(1, 1).put(quarter, 0, 3.5f, 5).put(pad, 3.5f, 0, 3).named("Close together", {0, 0}).park,
        3);
}

TEST_CASE("A rider for whom a line lines up does not restart for where the ride ends" *
          doctest::test_suite("long")) {
    using enum PartKind;
    rides_a_minute_without_a_restart(Site()
                                         .floor(1, 1)
                                         .put(quarter, -3.5f, 3.5f, 1)
                                         .put(kicker, 0, 0, 3)
                                         .put(bank, 3.5f, 3.5f)
                                         .named("Close together", {0, 0})
                                         .park,
                                     7);
}

TEST_CASE("A rider whose ride ends where a line lines up does not restart on the way there" *
          doctest::test_suite("long")) {
    using enum PartKind;
    rides_a_minute_without_a_restart(Site()
                                         .floor(1, 1)
                                         .put(square_rail, -3.5f, 3.5f, 6)
                                         .put(kicker, -3.5f, -3.5f, 3)
                                         .put(kicker, -3.5f, 0, 2)
                                         .put(quarter, 0, 3.5f, 4)
                                         .named("Close together", {0, 0})
                                         .park,
                                     4);
}

TEST_CASE("Whether any line starts from a floor is told floor by floor, for the floor nearest to the place") {
    auto with_a_pad = ground(16, 12), bare = ground(16, 12);
    with_a_pad.place = {-15, 0};
    bare.place = {15, 0};
    const Park park{with_a_pad, bare, offered(PartKind::pad, with_a_pad.place)};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    for (const kinetra::Vec2 place : {kinetra::Vec2{-10, 4}, {-20, -4}, {-24, 0}, {-3, 0}}) {
        CAPTURE(place.x);
        CHECK(lines.any_from(place));
    }
    for (const kinetra::Vec2 place : {kinetra::Vec2{15, 0}, {10, 4}, {24, 0}, {3, 0}}) {
        CAPTURE(place.x);
        CHECK_FALSE(lines.any_from(place));
    }
    const Park nothing{};
    CHECK_FALSE(Lines(nothing, park_scene(nothing)).any_from({0, 0}));
}

TEST_CASE("A place belongs to the floor of the level place nearest to it, on a floor and beside it") {
    auto left = ground(8, 6), right = ground(7, 9);
    left.place = {-4.6f, 0.3f};
    right.place = {4.1f, -0.5f};
    const Park park{left, right, offered(PartKind::pad, left.place)};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    struct Floor {
        std::optional<std::uint32_t> region;
        std::vector<kinetra::Vec2> places;
    };
    std::vector<Floor> floors;
    for (const kinetra::Vec2 on_it : {kinetra::Vec2{-7.5f, 0.3f}, right.place, left.place}) {
        floors.push_back({lines.region(on_it), lines.resting_places(on_it, 40)});
        REQUIRE_FALSE(floors.back().places.empty());
        REQUIRE(std::ranges::count(floors, floors.back().region, &Floor::region) == 1);
    }
    std::mt19937 random(1619);
    int beside = 0;
    for (int i = 0; i < 1000; ++i) {
        const float x = kinetra::uniform_between(random, -12, 12);
        const kinetra::Vec2 place{x, kinetra::uniform_between(random, -8, 8)};
        CAPTURE(place.x);
        CAPTURE(place.y);
        float least = std::numeric_limits<float>::max(), second = least;
        std::optional<std::uint32_t> nearest;
        for (const auto &floor : floors) {
            float away = std::numeric_limits<float>::max();
            for (const auto &there : floor.places)
                away = std::min(away, kinetra::distance(there, place));
            if (away < least)
                nearest = floor.region;
            second = std::min(second, std::max(away, least));
            least = std::min(least, away);
        }
        beside += !lines.level(place);
        if (second - least > 0.001f)
            CHECK(lines.region(place) == nearest);
    }
    CHECK(beside > 100);
}

TEST_CASE(
    "The places to rest are level, on the same floor and within reach, the ways straight on among them") {
    auto next = ground(8, 8);
    next.place = {9, 0};
    const Park park{ground(8, 8), next, offered(PartKind::pad, {-1, 0})};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const kinetra::Vec2 from{2.5f, 1.5f};
    REQUIRE(lines.level(from));
    const auto places = lines.resting_places(from, 5);
    REQUIRE_FALSE(places.empty());
    for (const auto &place : places) {
        CAPTURE(place.x);
        CAPTURE(place.y);
        CHECK(kinetra::distance(place, from) <= 5);
        CHECK(lines.level(place));
        CHECK(lines.region(place) == lines.region(from));
    }
    int ways = 0;
    for (const kinetra::Vec2 way : {kinetra::Vec2{1, 0}, {0, 1}})
        for (const auto &goal : lines.straight_on(from, way)) {
            CHECK(std::ranges::find(places, goal) != places.end());
            ++ways;
        }
    CHECK(ways > 0);
    CHECK(lines.resting_places({200, 0}, 5).empty());
    const Park nothing{};
    CHECK(Lines(nothing, park_scene(nothing)).resting_places({0, 0}, 5).empty());
}

TEST_CASE("Each place belongs to the floor it lies on, and off the floors to the nearest, however far away") {
    auto small = ground(8, 8);
    small.place = {9, 20};
    const Park park{ground(20, 14), small};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const auto large_floor = lines.region({0, 0}), small_floor = lines.region(small.place);
    REQUIRE(large_floor);
    REQUIRE(small_floor);
    REQUIRE(large_floor != small_floor);
    for (const float x : {-9.9f, -6.3f, 0.2f, 5.7f, 9.9f})
        for (const float y : {-6.9f, -3.1f, 2.6f, 6.9f}) {
            CAPTURE(x);
            CAPTURE(y);
            CHECK(lines.region({x, y}) == large_floor);
        }
    for (const float x : {-3.9f, 0.1f, 3.9f})
        for (const float y : {-3.9f, 0.1f, 3.9f}) {
            CAPTURE(x);
            CAPTURE(y);
            CHECK(lines.region(small.place + kinetra::Vec2{x, y}) == small_floor);
        }
    for (const kinetra::Vec2 off : {kinetra::Vec2{-90, 0}, {30, -20}, {0, -400}, {9, 10}, {-8, 16}})
        CHECK(lines.region(off) == large_floor);
    for (const kinetra::Vec2 off : {kinetra::Vec2{9, 40}, {20, 19}, {9, 13}, {400, 1000}})
        CHECK(lines.region(off) == small_floor);
}

TEST_CASE("A rider may rest anywhere on the own floor within reach, from a place on it or beside it") {
    constexpr float half = 4, from_the_edge = 1.5f, apart = 0.5f, near_enough = 0.35f, reach = 5;
    auto next = ground(2 * half, 2 * half);
    next.place = {2 * half + 1, 0};
    const Park park{ground(2 * half, 2 * half), next};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    for (const kinetra::Vec2 middle : {kinetra::Vec2{0, 0}, next.place})
        for (const kinetra::Vec2 off :
             {kinetra::Vec2{0, 0}, {2.2f, -1.3f}, {-3.9f, 3.9f}, {0.7f, half + 0.4f}}) {
            const kinetra::Vec2 from = middle + off;
            CAPTURE(from.x);
            CAPTURE(from.y);
            const auto places = lines.resting_places(from, reach);
            for (const auto &place : places) {
                CHECK(std::max(std::abs(place.x - middle.x), std::abs(place.y - middle.y)) < half);
                CHECK(kinetra::distance(place, from) <= reach);
            }
            for (float x = from_the_edge - half; x <= half - from_the_edge; x += apart)
                for (float y = from_the_edge - half; y <= half - from_the_edge; y += apart) {
                    const kinetra::Vec2 spot = middle + kinetra::Vec2{x, y};
                    if (kinetra::distance(spot, from) > reach - near_enough)
                        continue;
                    CAPTURE(spot.x);
                    CAPTURE(spot.y);
                    CHECK(std::ranges::any_of(places, [spot](kinetra::Vec2 place) {
                        return kinetra::distance(place, spot) <= near_enough;
                    }));
                }
        }
}

TEST_CASE(
    "A slope a rider rolls on belongs to its floor, and the places to rest lie on the level before it") {
    constexpr float run = 12.5f, foot = 1;
    const auto park = slope_to_a_platform(4, run);
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    const kinetra::Vec2 on_the_slope{-run / 2, 0}, before{-run - 2, 0}, above{1.5f, 0};
    REQUIRE(lines.level(on_the_slope));
    REQUIRE(lines.region(before));
    CHECK(lines.region(on_the_slope) == lines.region(before));
    CHECK(lines.region(above) != lines.region(before));
    const auto places = lines.resting_places(on_the_slope, 2 * run);
    CHECK_FALSE(places.empty());
    for (const auto &place : places) {
        CAPTURE(place.x);
        CHECK(place.x < foot - run);
    }
    CHECK(lines.resting_places(on_the_slope, 2).empty());
}

TEST_CASE(
    "Any two places of a floor split by walls have a route, level all the way, and two floors have none") {
    auto next = ground(8, 14);
    next.place = {12, 0};
    const auto wall = [](kinetra::Vec2 place) {
        return Part{.kind = PartKind::platform,
                    .place = place,
                    .sizes = {{Size::length, 1}, {Size::width, 11}, {Size::height, 1}}};
    };
    const Park park{ground(14, 14), next, wall({-2.5f, -1.5f}), wall({2.5f, 1.5f})};
    REQUIRE(park_problems(park).empty());
    const Lines lines(park, park_scene(park));
    std::mt19937 random(1846);
    const auto somewhere = [&] {
        const float x = kinetra::uniform_between(random, -7, 16);
        return kinetra::Vec2{x, kinetra::uniform_between(random, -7, 7)};
    };
    int joined = 0, apart = 0;
    for (int i = 0; i < 300; ++i) {
        const kinetra::Vec2 from = somewhere(), to = somewhere();
        if (!lines.level(from) || !lines.level(to))
            continue;
        CAPTURE(from.x);
        CAPTURE(from.y);
        CAPTURE(to.x);
        CAPTURE(to.y);
        const auto route = lines.route(from, to);
        const bool same_floor = (from.x < 7.5f) == (to.x < 7.5f);
        REQUIRE(route.empty() != same_floor);
        ++(same_floor ? joined : apart);
        kinetra::Vec2 before = from;
        for (const auto &corner : route) {
            for (int step = 0; step <= 20; ++step)
                REQUIRE(lines.level(before + (corner - before) * (static_cast<float>(step) / 20)));
            before = corner;
        }
        if (same_floor)
            CHECK(kinetra::distance(before, to) < 0.01f);
    }
    CHECK(joined > 30);
    CHECK(apart > 30);
}

TEST_CASE("Riders who start on a bare floor stay on it, also when the floor next to it has a part to ride") {
    auto with_a_pad = ground(14, 12), bare = ground(14, 12);
    with_a_pad.place = {-9, 0};
    bare.place = {9, 0};
    const Park park{with_a_pad, bare, offered(PartKind::pad, with_a_pad.place)};
    REQUIRE(park_problems(park).empty());
    Riders riders(park, 8, 2);
    std::vector<std::size_t> on_the_bare_floor;
    for (std::size_t rider = 0; rider < riders.count(); ++rider)
        if (place_of(riders.rider(rider)).x > 0)
            on_the_bare_floor.push_back(rider);
    REQUIRE_FALSE(on_the_bare_floor.empty());
    REQUIRE(on_the_bare_floor.size() < riders.count());
    for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick) {
        riders.step();
        for (const std::size_t rider : on_the_bare_floor) {
            REQUIRE_FALSE(riders.controls(rider).restart);
            REQUIRE(place_of(riders.rider(rider)).x > 0);
        }
    }
}

TEST_CASE("Two riders with a one-way bank between their floor and a bare one both ride it again every 30 s" *
          doctest::test_suite("long")) {
    for (const int turn : {0, 5})
        for (std::uint32_t seed = 1; seed <= 2; ++seed) {
            CAPTURE(turn);
            CAPTURE(seed);
            Watch watch(turned(one_way_over_a_bank(), turn), 2, seed);
            REQUIRE(watch.riders.count() == 2);
            std::vector<std::uint32_t> before(watch.riders.count());
            for (int half_minute = 0; half_minute < 3; ++half_minute) {
                CAPTURE(half_minute);
                watch.go(30);
                for (std::size_t rider = 0; rider < before.size(); ++rider) {
                    CAPTURE(rider);
                    const auto now = parts_ridden(watch, rider);
                    CHECK(now > before[rider]);
                    before[rider] = now;
                }
            }
            watch.check_ride();
        }
}

TEST_CASE(
    "A rider restarts only from a floor without a line or after two seconds in one place, and at the own "
    "start" *
    doctest::test_suite("long")) {
    int from_a_bare_floor = 0;
    for (const auto &park : {one_way_over_a_bank(), small_park(), random_park(5, 12), random_park(6, 12)}) {
        const Lines lines(park, park_scene(park));
        Riders riders(park, 3, 5);
        REQUIRE(riders.count() >= 2);
        std::vector<kinetra::Vec2> starts;
        for (std::size_t rider = 0; rider < riders.count(); ++rider)
            starts.push_back(place_of(riders.rider(rider)));
        auto last = starts, stays = starts;
        std::vector<int> stayed(starts.size());
        for (int tick = 0; tick < 40 * feel::ticks_per_second; ++tick) {
            riders.step();
            for (std::size_t rider = 0; rider < starts.size(); ++rider) {
                CAPTURE(rider);
                CAPTURE(tick);
                const auto here = place_of(riders.rider(rider));
                if (riders.controls(rider).restart) {
                    const bool bare = !lines.any_from(last[rider]);
                    from_a_bare_floor += bare ? 1 : 0;
                    REQUIRE((bare || stayed[rider] >= 2 * feel::ticks_per_second));
                    REQUIRE(kinetra::distance(here, starts[rider]) < 0.05f);
                }
                last[rider] = here;
                ++stayed[rider];
                if (kinetra::distance(here, stays[rider]) > same_place) {
                    stays[rider] = here;
                    stayed[rider] = 0;
                }
            }
        }
    }
    CHECK(from_a_bare_floor > 0);
}
