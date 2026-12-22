#include "build_helpers.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using doctest::Approx;

namespace {

Part platform(kinetra::Vec2 place) {
    return {.kind = PartKind::platform,
            .place = place,
            .sizes = {{Size::length, 6}, {Size::width, 6}, {Size::height, 1}}};
}
Part ledge(kinetra::Vec2 place) {
    return {.kind = PartKind::ledge,
            .place = place,
            .sizes = {{Size::length, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}}};
}
Part bank(kinetra::Vec2 place) {
    return {.kind = PartKind::bank,
            .place = place,
            .sizes = {{Size::length, 2}, {Size::width, 4}, {Size::height, 1}}};
}
Part down_rail(kinetra::Vec2 place) {
    return {.kind = PartKind::down_rail,
            .surface = Surface::metal,
            .place = place,
            .sizes = {{Size::run, 2}, {Size::width, 0.06f}, {Size::height, 0.5f}, {Size::drop, 1}}};
}

using Indices = std::vector<std::size_t>;

}

TEST_CASE("The grid of the builder is half a metre and a turn is 45 degrees") {
    CHECK(placing_grid == 0.5f);
    CHECK(placing_turn_degrees == 45);
    CHECK(on_grid({0.24f, -0.24f}) == kinetra::Vec2{0, 0});
    CHECK(on_grid({0.26f, -0.26f}) == kinetra::Vec2{0.5f, -0.5f});
    CHECK(on_grid({-7.3f, 499.9f}) == kinetra::Vec2{-7.5f, 500});
}

TEST_CASE("A placed part lands on the grid, on the ground or on the highest floor below it") {
    Builder builder({wide_ground()});
    CHECK(builder.place(platform({0.2f, -0.1f})).allowed());
    CHECK(builder.park().back().place == kinetra::Vec2{0, 0});
    CHECK(builder.park().back().base == 0);
    CHECK(builder.place(ledge({1.1f, 0.9f})).allowed());
    CHECK(builder.park().back().place == kinetra::Vec2{1, 1});
    CHECK(builder.park().back().base == 1);
    const Part pad{.kind = PartKind::pad,
                   .place = {-1, -1},
                   .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.25f}}};
    CHECK(builder.place(pad).allowed());
    CHECK(builder.place(ledge({-1, -1})).allowed());
    CHECK(builder.park().back().base == 1.25f);
    CHECK(builder.place(ledge({10, 0})).allowed());
    CHECK(builder.park().back().base == 0);
    CHECK(park_problems(builder.park()).empty());
}

TEST_CASE("Asking changes nothing and gives the parts as they would stand") {
    const Park before{wide_ground(), platform({0, 0})};
    const Builder builder(before);
    const auto place = builder.try_place(ledge({1.1f, 1}));
    CHECK(place.allowed());
    REQUIRE(place.parts.size() == 1);
    CHECK(place.at == Indices{2});
    CHECK(place.parts.front().base == 1);
    CHECK(builder.try_move(1, {5, 5}).allowed());
    CHECK(builder.try_turn(1).allowed());
    CHECK_FALSE(builder.try_place(platform({1, 1})).allowed());
    CHECK(builder.park() == before);
    CHECK_FALSE(builder.can_undo());
}

TEST_CASE("A refused place says why, names what is in the way and changes nothing") {
    struct Case {
        Part part;
        std::string why;
        std::optional<std::size_t> in_the_way;
    };
    auto wide = ledge({0, 10});
    wide.sizes[Size::width] = 9;
    auto across = down_rail({10, 0});
    across.turn = 1;
    const float nowhere = std::numeric_limits<float>::quiet_NaN();
    const float horizon = std::numeric_limits<float>::infinity();
    Builder builder({wide_ground(), platform({0, 0}), bank({10, 0})});
    const auto before = builder.park();
    for (const auto &[part, why, in_the_way] :
         {Case{ledge({3, 0}), "ledge hangs over the edge of the platform", 1},
          Case{platform({3, 0}), "platform hangs over the edge of the platform", 1},
          Case{platform({10, 3}), "bank and platform take the same place", 2},
          Case{down_rail({10.5f, 0}), "down rail does not follow the bank", 2},
          Case{across, "down rail does not follow the bank", 2},
          Case{down_rail({-10, 0}), "down rail ends under the ground", std::nullopt},
          Case{wide, "ledge has a width out of its limits", std::nullopt},
          Case{ledge({nowhere, 0}), "ledge stands outside the park", std::nullopt},
          Case{ledge({0, horizon}), "ledge stands outside the park", std::nullopt}}) {
        CAPTURE(why);
        const auto asked = builder.try_place(part);
        CHECK(asked.refusal == why);
        CHECK(asked.in_the_way == in_the_way);
        CHECK(asked.parts.size() == 1);
        CHECK(builder.place(part).refusal == why);
        CHECK(builder.park() == before);
        CHECK_FALSE(builder.can_undo());
    }
    CHECK(builder.move(1, {10, 0}).refusal == "platform and bank take the same place");
    CHECK(builder.move(1, {0, horizon}).refusal == "platform stands outside the park");
    CHECK(builder.park() == before);
}

TEST_CASE("What stands on a part moves and turns along with it") {
    Builder builder({wide_ground(), platform({0, 0})});
    CHECK(builder.place(ledge({1, 2})).allowed());
    CHECK(builder.place(platform({10, 10})).allowed());
    CHECK(builder.together(1) == Indices{1, 2});
    CHECK(builder.together(2) == Indices{2});
    CHECK(builder.move(1, {-5, 4}).allowed());
    CHECK(builder.park()[1].place == kinetra::Vec2{-5, 4});
    CHECK(builder.park()[2].place == kinetra::Vec2{-4, 6});
    CHECK(builder.turn(1, 2).allowed());
    CHECK(builder.park()[2].place.x == Approx(-7));
    CHECK(builder.park()[2].place.y == Approx(5));
    CHECK(builder.park()[2].turn == 2);
    CHECK(builder.move(1, {10, 9.6f}).refusal == "platform hangs over the edge of the platform");
    for (int turn = 0; turn < turns; ++turn)
        CHECK(builder.turn(1, -1).allowed());
    CHECK(builder.park()[2].turn == 2);
    CHECK(builder.park()[2].place.x == Approx(-7));
    CHECK(builder.park()[2].place.y == Approx(5));
}

TEST_CASE("What stands on a part keeps standing when the part gets another height") {
    Builder builder({wide_ground(), platform({0, 0})});
    const Part pad{.kind = PartKind::pad,
                   .place = {10, 0},
                   .sizes = {{Size::length, 3}, {Size::width, 3}, {Size::height, 0.25f}}};
    CHECK(builder.place(pad).allowed());
    CHECK(builder.place(ledge({10, 0})).allowed());
    CHECK(builder.move(2, {0, 0}).allowed());
    CHECK(builder.park()[2].base == 1);
    CHECK(builder.park()[3].base == 1.25f);
    CHECK(builder.together(1) == Indices{1, 2, 3});
    CHECK(builder.move(2, {-10, 0}).allowed());
    CHECK(builder.park()[3].base == 0.25f);
    CHECK(park_problems(builder.park()).empty());
}

TEST_CASE("A part that also stands without the moved part stays where it is") {
    const Part down_ledge{
        .kind = PartKind::down_ledge,
        .place = {3, 0},
        .sizes = {
            {Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}};
    Builder builder({wide_ground(), platform({0, 0}), bank({4, 0})});
    CHECK(builder.place(down_ledge).allowed());
    CHECK(builder.together(2) == Indices{2});
    CHECK(builder.together(1) == Indices{1, 3});
}

TEST_CASE("A down rail finds the top of its bank and goes where the bank goes") {
    Builder builder({wide_ground(), bank({0, 0})});
    CHECK(builder.place(down_rail({0, 0})).allowed());
    CHECK(builder.park()[2].base == 1);
    CHECK(builder.move(2, {0.5f, 0}).refusal == "down rail does not follow the bank");
    CHECK(builder.turn(2).refusal == "down rail does not follow the bank");
    CHECK(builder.turn(1).allowed());
    CHECK(builder.park()[2].turn == 1);
    CHECK(builder.move(1, {5, 5}).allowed());
    CHECK(builder.park()[2].place == kinetra::Vec2{5, 5});
}

TEST_CASE("Removing a part takes what stands on it, and undo brings all of it back in its order") {
    Builder builder({wide_ground(), platform({0, 0}), ledge({10, 0})});
    CHECK(builder.place(ledge({0, 1})).allowed());
    const auto before = builder.park();
    CHECK(builder.remove(1) == 2);
    CHECK(builder.park() == Park{before[0], before[2]});
    CHECK(builder.undo());
    CHECK(builder.park() == before);
    CHECK(builder.undo());
    CHECK_FALSE(builder.undo());
    CHECK(builder.park().size() == 3);
}

TEST_CASE("A move to the same place is no step to undo") {
    Builder builder({wide_ground(), platform({0, 0})});
    CHECK(builder.move(1, {0.1f, 0}).allowed());
    CHECK(builder.turn(1, turns).allowed());
    CHECK_FALSE(builder.can_undo());
}

TEST_CASE("A part that is not there cannot be moved, turned or removed") {
    Builder builder({wide_ground()});
    CHECK_THROWS_AS(builder.move(1, {0, 0}), std::out_of_range);
    CHECK_THROWS_AS(builder.turn(1), std::out_of_range);
    CHECK_THROWS_AS(builder.remove(1), std::out_of_range);
}

TEST_CASE("A full park refuses one more part and still lets its parts move") {
    Park park{wide_ground()};
    park.front().sizes[Size::length] = park.front().sizes[Size::width] = 100;
    for (int at = 1; park.size() < most_parts; ++at) {
        const int row = at / 20;
        park.push_back(ledge({static_cast<float>(at % 20) * 3, static_cast<float>(row) * 3}));
    }
    Builder builder(park);
    CHECK(builder.place(ledge({-10, -10})).refusal == "the park is full: it holds at most 200 parts");
    CHECK(builder.move(5, {-10, -10}).allowed());
    CHECK(builder.remove(5) == 1);
    CHECK(builder.place(ledge({-20, -10})).allowed());
}

TEST_CASE("Any row of steps keeps the park valid, and undoing them walks back through the same parks") {
    std::size_t steps = 0, most = 0;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        CAPTURE(seed);
        std::mt19937 random{seed};
        Builder builder({wide_ground()});
        std::vector<Park> seen{builder.park()};
        for (int step = 0; step < 80; ++step) {
            random_step(builder, random);
            if (builder.park() == seen.back())
                continue;
            const auto problems = park_problems(builder.park());
            REQUIRE_MESSAGE(problems.empty(), problems.front().text);
            seen.push_back(builder.park());
        }
        steps += seen.size() - 1;
        most = std::max(most, builder.park().size());
        while (seen.size() > 1) {
            REQUIRE(builder.can_undo());
            seen.pop_back();
            CHECK(builder.undo());
            REQUIRE(builder.park() == seen.back());
        }
        CHECK_FALSE(builder.can_undo());
    }
    CHECK(steps > 200);
    CHECK(most > 12);
}

TEST_CASE("A park with problems cannot be built on") {
    CHECK_THROWS_AS((Builder{{platform({0, 0}), ledge({0, 0})}}), std::invalid_argument);
    CHECK(Builder{reference_park()}.park() == reference_park());
}
