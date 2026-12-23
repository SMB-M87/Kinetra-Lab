#include "build_helpers.h"

#include "skatepark/pieces.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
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

TEST_CASE("Every part of the reference park, on the grid or not, may be moved to its own place") {
    Builder builder(reference_park());
    for (std::size_t part = 0; part < builder.park().size(); ++part) {
        CAPTURE(part);
        const auto place = builder.park()[part].place;
        for (const kinetra::Vec2 aside : {kinetra::Vec2{0, 0}, {0.2f, -0.2f}}) {
            const auto moved = builder.move(part, place + aside);
            CHECK_MESSAGE(moved.allowed(), moved.refusal);
        }
    }
    CHECK(builder.park() == reference_park());
    CHECK_FALSE(builder.can_undo());
}

TEST_CASE("A part off the grid moves in steps of the grid and can be put back where it was") {
    auto park = reference_park();
    std::erase_if(park, [](const Part &part) { return part.kind == PartKind::terrain; });
    Builder builder(park);
    constexpr std::size_t quarter = 5;
    const auto start = builder.park()[quarter];
    REQUIRE(start.kind == PartKind::quarter);
    CHECK(builder.move(quarter, start.place + kinetra::Vec2{0.1f, -3.1f}).allowed());
    const auto moved = builder.park()[quarter].place - start.place;
    CHECK(moved.x == Approx(0));
    CHECK(moved.y == Approx(-3));
    CHECK(builder.move(quarter, start.place).allowed());
    CHECK(kinetra::distance(builder.park()[quarter].place, start.place) < 1e-5f);
}

TEST_CASE("A part carried off the grid by a turn of 45 degrees may be moved to its own place") {
    int asked = 0;
    for (int column = -4; column <= 4; ++column)
        for (int row = -4; row <= 4; ++row) {
            CAPTURE(column);
            CAPTURE(row);
            Builder builder({wide_ground(), platform({0, 0})});
            const kinetra::Vec2 place{static_cast<float>(column) * placing_grid,
                                      static_cast<float>(row) * placing_grid};
            if (!builder.place(ledge(place)).allowed() || !builder.turn(1).allowed())
                continue;
            ++asked;
            const auto before = builder.park()[2];
            CHECK(builder.move(2, before.place).refusal.empty());
            CHECK(builder.park()[2] == before);
        }
    CHECK(asked > 60);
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

TEST_CASE("A bank under half of a down ledge is refused, so that the park stays without problems") {
    const Part down_ledge{
        .kind = PartKind::down_ledge,
        .place = {3, 0},
        .sizes = {
            {Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}};
    Builder builder({wide_ground()});
    auto narrow = platform({0, 0});
    narrow.sizes[Size::width] = 1;
    REQUIRE(builder.place(narrow).allowed());
    REQUIRE(builder.place(down_ledge).allowed());

    SUBCASE("placed there") {
        CHECK_FALSE(builder.place(bank({4, 2})).allowed());
    }
    SUBCASE("moved there") {
        REQUIRE(builder.place(bank({4, 10})).allowed());
        CHECK_FALSE(builder.move(3, {4, 2}).allowed());
    }
    SUBCASE("turned there") {
        auto away = bank({4, 2});
        away.turn = 6;
        REQUIRE(builder.place(away).allowed());
        CHECK_FALSE(builder.turn(3, 2).allowed());
    }
    CHECK(park_problems(builder.park()).empty());
}

TEST_CASE("A part moved to its own place or turned all the way round leaves what stands on it alone") {
    for (int turn = 0; turn < turns; ++turn)
        for (const float x : {-7.5f, -3.0f, 0.5f, 4.0f, 9.5f})
            for (const float y : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
                CAPTURE(turn);
                CAPTURE(x);
                CAPTURE(y);
                Builder builder({wide_ground()});
                auto below = platform({x, 3.5f});
                below.turn = turn;
                REQUIRE(builder.place(below).allowed());
                REQUIRE(builder.place(ledge({x + 0.5f, 3.5f + y})).allowed());
                const auto before = builder.park();
                CHECK(builder.move(1, {x, 3.5f}).allowed());
                CHECK(builder.turn(1, turns).allowed());
                CHECK(builder.park() == before);
                REQUIRE(builder.undo());
                CHECK(builder.park().size() == 2);
            }
}

TEST_CASE("A stack of three floors moves, turns and goes as one, and each comes back with one undo") {
    Builder builder({wide_ground()});
    auto upper = platform({1, 0});
    upper.sizes[Size::length] = upper.sizes[Size::width] = 3;
    REQUIRE(builder.place(platform({0, 0})).allowed());
    REQUIRE(builder.place(ledge({8, 8})).allowed());
    REQUIRE(builder.place(upper).allowed());
    REQUIRE(builder.move(2, {1, 1}).allowed());
    REQUIRE(builder.place(ledge({8, 8})).allowed());
    const auto before = builder.park();
    CHECK(before[2].base == 2);
    CHECK(builder.together(1) == Indices{1, 2, 3});
    CHECK(builder.together(3) == Indices{2, 3});

    REQUIRE(builder.move(1, {-5, 4}).allowed());
    CHECK(builder.park()[3].place == kinetra::Vec2{-4, 4});
    CHECK(builder.park()[2].place == kinetra::Vec2{-4, 5});
    CHECK(builder.park()[2].base == 2);
    REQUIRE(builder.turn(1, 2).allowed());
    CHECK(builder.park()[3].place == kinetra::Vec2{-5, 5});
    CHECK(builder.park()[2].place == kinetra::Vec2{-6, 5});
    CHECK(builder.park()[2].turn == 2);
    CHECK(builder.remove(1) == 3);
    CHECK(builder.park() == Park{before[0], before[4]});

    CHECK(builder.undo());
    CHECK(builder.undo());
    CHECK(builder.undo());
    CHECK(builder.park() == before);
}

TEST_CASE("A part across two platforms goes along with either of them") {
    Builder builder({wide_ground()});
    REQUIRE(builder.place(platform({0, 0})).allowed());
    REQUIRE(builder.place(platform({6, 0})).allowed());
    REQUIRE(builder.place(ledge({3, 0})).allowed());
    const auto before = builder.park();
    for (const std::size_t floor : {std::size_t{1}, std::size_t{2}}) {
        CAPTURE(floor);
        CHECK(builder.together(floor) == Indices{floor, 3});
        CHECK(builder.remove(floor) == 2);
        CHECK(builder.park().size() == 2);
        CHECK(builder.undo());
        CHECK(builder.park() == before);
    }
}

TEST_CASE("A platform stays when what stands on it would leave the park") {
    Builder builder({wide_ground()});
    REQUIRE(builder.place(platform({0, 0})).allowed());
    REQUIRE(builder.place(ledge({2, 0})).allowed());
    const auto before = builder.park();
    const auto answer = builder.move(1, {499, 0});
    CHECK(answer.refusal == "ledge stands outside the park");
    CHECK(answer.at == Indices{1, 2});
    CHECK(builder.park() == before);
    CHECK(builder.move(1, {498, 0}).allowed());
    CHECK(builder.park()[2].place == kinetra::Vec2{500, 0});
}

TEST_CASE("A turn back is the same as the turns that complete the round") {
    for (int steps = 1; steps < turns; ++steps) {
        CAPTURE(steps);
        auto start = platform({0, 0});
        start.turn = 3;
        Builder back({wide_ground(), start});
        Builder onward = back;
        CHECK(back.turn(1, -steps).allowed());
        CHECK(onward.turn(1, turns - steps).allowed());
        CHECK(back.park() == onward.park());
        CHECK(back.park()[1].turn == (3 + turns - steps) % turns);
    }
}

TEST_CASE("Doing gives the answer that asking gave, and only what is allowed can be undone") {
    std::mt19937 random{262};
    Builder builder({wide_ground()});
    const auto kinds = choices();
    int refusals = 0, changes = 0;
    for (int step = 0; step < 150; ++step) {
        CAPTURE(step);
        const auto before = builder.park();
        const float x = kinetra::uniform_between(random, -5, 5);
        const float y = kinetra::uniform_between(random, -5, 5);
        auto part =
            kinds[static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(kinds.size())))];
        part.place = {x, y};
        part.turn = kinetra::uniform_index(random, turns);
        const auto chosen =
            static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(before.size())));
        const int what = kinetra::uniform_index(random, 3);
        const auto asked = what == 0 || chosen == 0 ? builder.try_place(part)
                           : what == 1              ? builder.try_move(chosen, {x, y})
                                                    : builder.try_turn(chosen, 1);
        CHECK(builder.park() == before);
        const auto done = what == 0 || chosen == 0 ? builder.place(part)
                          : what == 1              ? builder.move(chosen, {x, y})
                                                   : builder.turn(chosen, 1);
        CHECK(done.at == asked.at);
        CHECK(done.parts == asked.parts);
        CHECK(done.refusal == asked.refusal);
        CHECK(done.in_the_way == asked.in_the_way);
        REQUIRE(done.at.size() == done.parts.size());
        if (!done.allowed()) {
            ++refusals;
            CHECK(builder.park() == before);
            continue;
        }
        for (std::size_t each = 0; each < done.at.size(); ++each)
            CHECK(builder.park()[done.at[each]] == done.parts[each]);
        changes += builder.park() == before ? 0 : 1;
    }
    CHECK(refusals > 0);
    CHECK(changes > 0);
    while (builder.undo())
        --changes;
    CHECK(changes == 0);
    CHECK(builder.park() == Park{wide_ground()});
}

TEST_CASE("A part whose sizes are allowed but cannot be built is refused with the reason") {
    const std::array parts{Part{.kind = PartKind::square_rail,
                                .surface = Surface::metal,
                                .sizes = {{Size::length, 2}, {Size::width, 0.2f}, {Size::height, 0.1f}}},
                           Part{.kind = PartKind::bank,
                                .sizes = {{Size::length, 15},
                                          {Size::width, 30},
                                          {Size::height, 0.177158f},
                                          {Size::deck, 0.01019f}}},
                           Part{.kind = PartKind::funbox,
                                .sizes = {{Size::length, 1},
                                          {Size::width, 15},
                                          {Size::height, 0.1f},
                                          {Size::deck, 0.2f},
                                          {Size::deck_width, 0.2f},
                                          {Size::ledge_height, 3},
                                          {Size::bench_length, 15},
                                          {Size::bench_width, 0.0001425f},
                                          {Size::bench_height, 0.50451f}}},
                           Part{.kind = PartKind::down_ledge,
                                .sizes = {{Size::length, 1.5e-05f},
                                          {Size::run, 15},
                                          {Size::width, 3},
                                          {Size::height, 2},
                                          {Size::drop, 5}}},
                           Part{.kind = PartKind::speed_bump,
                                .sizes = {{Size::length, 10},
                                          {Size::width, 20},
                                          {Size::height, 0.05f},
                                          {Size::radius, 6.7827f},
                                          {Size::crest_radius, 0.02f}}}};
    const Builder flat({wide_ground()});
    const Builder sloping(
        {wide_ground(),
         {.kind = PartKind::bank,
          .sizes = {{Size::length, 15}, {Size::width, 4}, {Size::height, 5}, {Size::deck, 1}}}});
    for (auto part : parts) {
        const std::string kind(name(part.kind));
        CAPTURE(kind);
        const bool falls = part.sizes[Size::drop] > 0;
        const auto &builder = falls ? sloping : flat;
        part.place = {falls ? 0.5f : 0.0f, 0};
        part.base = part.sizes[Size::drop];
        REQUIRE_FALSE(size_problem(part));
        CHECK_THROWS_AS(park_scene({part}), std::logic_error);
        const auto attempt = builder.try_place(part);
        CHECK(attempt.refusal == kind + " cannot be built in these sizes");
        CHECK_FALSE(attempt.in_the_way);
        auto park = builder.park();
        park.push_back(part);
        const auto problems = park_problems(park);
        REQUIRE(problems.size() == 1);
        CHECK(problems.front().part == park.size() - 1);
        CHECK(problems.front().text == attempt.refusal);
        CHECK_THROWS_AS(Builder{park}, std::invalid_argument);
    }
}

TEST_CASE("A move with a turn is one step, and ends where the move and the turn apart end") {
    Park park{skatepark::testing::wide_ground()};
    park.push_back({.kind = PartKind::platform,
                    .place = {2, 3},
                    .sizes = {{Size::length, 4}, {Size::width, 4}, {Size::height, 1}}});
    park.push_back({.kind = PartKind::pad,
                    .place = {2.5f, 3.5f},
                    .base = 1,
                    .turn = 7,
                    .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.25f}}});
    for (int steps = -skatepark::turns; steps <= skatepark::turns; ++steps) {
        CAPTURE(steps);
        Builder together(park), apart(park);
        REQUIRE(together.move(1, {-6, -5}, steps).allowed());
        REQUIRE(apart.move(1, {-6, -5}).allowed());
        REQUIRE(apart.turn(1, steps).allowed());
        for (std::size_t each = 1; each < park.size(); ++each) {
            const auto &one = together.park()[each], &other = apart.park()[each];
            CHECK(one.turn == other.turn);
            CHECK(one.turn >= 0);
            CHECK(one.turn < skatepark::turns);
            CHECK(kinetra::distance(one.place, other.place) < 0.001f);
            CHECK(one.base == other.base);
        }
        CHECK(together.undo());
        CHECK(together.park() == park);
        CHECK_FALSE(together.can_undo());
    }
}
