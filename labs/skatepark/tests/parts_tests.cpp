#include "skatepark/parts.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace skatepark;
using doctest::Approx;

namespace {

template <class Name> std::vector<Name> all() {
    std::vector<Name> names;
    for (std::size_t at = 0; at < static_cast<std::size_t>(Name::count); ++at)
        names.push_back(static_cast<Name>(at));
    return names;
}

template <class Name> void check_names() {
    std::set<std::string> seen;
    for (const auto each : all<Name>()) {
        CHECK_FALSE(name(each).empty());
        CHECK(seen.insert(std::string(name(each))).second);
    }
}

Part bank() {
    return {.kind = PartKind::bank,
            .sizes = {{Size::length, 3}, {Size::width, 2}, {Size::height, 1}, {Size::deck, 1}}};
}

Part terrain() {
    return {.kind = PartKind::terrain,
            .surface = Surface::grass,
            .grid = {.across = {0, 1, 5}, .along = {-2, 2}, .heights = {0, 1, 2, 3, 4, 5}}};
}

}

TEST_CASE("Every part kind, surface and size has a name of its own") {
    check_names<PartKind>();
    check_names<Surface>();
    check_names<Size>();
}

TEST_CASE("Each size of each kind is held between its limits, and a size the kind lacks is refused") {
    for (const auto kind : all<PartKind>()) {
        CAPTURE(name(kind));
        const auto limits = size_limits(kind);
        CHECK(limits.empty() == (kind == PartKind::terrain));
        Part part{.kind = kind};
        for (const auto &limit : limits) {
            CHECK(limit.minimum < limit.maximum);
            part.sizes[limit.size] = limit.minimum;
        }
        for (const auto &limit : limits) {
            CAPTURE(name(limit.size));
            for (const float wrong :
                 {limit.minimum - 0.5f, limit.maximum + 0.5f, std::numeric_limits<float>::quiet_NaN()}) {
                auto changed = part;
                changed.sizes[limit.size] = wrong;
                const auto problem = size_problem(changed);
                REQUIRE(problem);
                CHECK(problem->find(name(limit.size)) != std::string::npos);
            }
        }
        for (const auto size : all<Size>()) {
            bool known = false;
            for (const auto &limit : limits)
                known = known || limit.size == size;
            auto changed = part;
            changed.sizes[size] = known ? changed.sizes[size] : 1.f;
            if (!known)
                CHECK(size_problem(changed).value_or("").find("has no " + std::string(name(size))) !=
                      std::string::npos);
        }
    }
}

TEST_CASE("A part outside the park, with an unknown turn or with a grid it does not use is refused") {
    CHECK_FALSE(size_problem(bank()));
    auto part = bank();
    part.turn = turns;
    CHECK(size_problem(part));
    part = bank();
    part.turn = -1;
    CHECK(size_problem(part));
    part = bank();
    part.place.x = 1e6f;
    CHECK(size_problem(part));
    part = bank();
    part.base = -1;
    CHECK(size_problem(part));
    part = bank();
    part.grid = terrain().grid;
    CHECK(size_problem(part));
}

TEST_CASE("Sizes that contradict each other are refused") {
    const Sizes quarter{{Size::radius, 1}, {Size::height, 1}, {Size::width, 2}};
    CHECK_FALSE(size_problem({.kind = PartKind::quarter, .sizes = quarter}));
    auto steep = quarter;
    steep[Size::height] = 1.5f;
    CHECK(size_problem({.kind = PartKind::quarter, .sizes = steep}));

    const Sizes stairs{{Size::length, 2}, {Size::width, 2}, {Size::height, 1}, {Size::steps, 4}};
    CHECK_FALSE(size_problem({.kind = PartKind::stairs, .sizes = stairs}));
    auto broken = stairs;
    broken[Size::steps] = 4.5f;
    CHECK(size_problem({.kind = PartKind::stairs, .sizes = broken}));

    const Sizes bowl{{Size::length, 8},         {Size::width, 6},        {Size::height, 2},
                     {Size::radius, 1.5f},      {Size::basin_length, 4}, {Size::basin_width, 2},
                     {Size::basin_offset, 0.5f}};
    CHECK_FALSE(size_problem({.kind = PartKind::bowl, .sizes = bowl}));
    auto aside = bowl;
    aside[Size::basin_offset] = -0.75f;
    CHECK(size_problem({.kind = PartKind::bowl, .sizes = aside}));
}

TEST_CASE("Terrain needs rising lines and one height for each crossing") {
    CHECK_FALSE(size_problem(terrain()));
    CHECK(terrain().grid.at(2, 1) == 5);
    auto part = terrain();
    part.grid.heights.pop_back();
    CHECK(size_problem(part));
    part = terrain();
    part.grid.across = {0, 5, 1};
    CHECK(size_problem(part));
    part = terrain();
    part.grid.along = {2};
    CHECK(size_problem(part));
    part = terrain();
    part.grid.heights[1] = std::numeric_limits<float>::infinity();
    CHECK(size_problem(part));
    CHECK(size_problem({.kind = PartKind::terrain}));
}

TEST_CASE("A quarter runs as far as its arc: its radius when it ends upright, less when it stops early") {
    Part part{.kind = PartKind::quarter, .sizes = {{Size::radius, 2}, {Size::height, 2}, {Size::width, 2}}};
    CHECK(ramp_run(part) == Approx(2));
    part.sizes[Size::height] = 0.8f;
    CHECK(ramp_run(part) == Approx(1.6f));
}

TEST_CASE("A turned part keeps its size and points its low side the right way") {
    for (int turn = 0; turn < turns; ++turn) {
        CAPTURE(turn);
        auto part = bank();
        part.place = {10, -3};
        part.turn = turn;
        CHECK(footprint(part).count == 4);
        const auto low = in_park(part, {extent(part).max.x, 0}) - part.place;
        CHECK(kinetra::length(low) == Approx(2));
        CHECK(kinetra::distance(
                  low, kinetra::rotated({2, 0}, static_cast<float>(turn) * kinetra::asin(1) / 2)) < 1e-5f);
    }
}

TEST_CASE("A limit itself is allowed, and the first value past it is not") {
    constexpr float endless = std::numeric_limits<float>::infinity();
    for (const auto kind : all<PartKind>()) {
        if (kind == PartKind::terrain)
            continue;
        CAPTURE(name(kind));
        Part smallest{.kind = kind};
        for (const auto &limit : size_limits(kind))
            smallest.sizes[limit.size] = limit.size == Size::basin_offset ? 0 : limit.minimum;
        smallest.base = smallest.sizes[Size::drop];
        CHECK(size_problem(smallest).value_or("") == "");
        for (const auto &limit : size_limits(kind)) {
            CAPTURE(name(limit.size));
            const auto refused_as_limit = [&](float value) {
                auto part = smallest;
                part.sizes[limit.size] = value;
                return size_problem(part).value_or("").find("out of its limits") != std::string::npos;
            };
            CHECK_FALSE(refused_as_limit(limit.minimum));
            CHECK_FALSE(refused_as_limit(limit.maximum));
            CHECK(refused_as_limit(std::nextafter(limit.minimum, -endless)));
            CHECK(refused_as_limit(std::nextafter(limit.maximum, endless)));
        }
    }
}

TEST_CASE("A place or height that is no number, and an unknown kind or surface, are refused") {
    for (const float wrong :
         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        auto part = bank();
        part.place.x = wrong;
        CHECK(size_problem(part));
        part = bank();
        part.place.y = wrong;
        CHECK(size_problem(part));
        part = bank();
        part.base = wrong;
        CHECK(size_problem(part));
    }
    auto part = bank();
    part.kind = PartKind::count;
    CHECK(size_problem(part));
    part = bank();
    part.surface = Surface::count;
    CHECK(size_problem(part));
}

TEST_CASE("What runs down may end on the ground, not under it") {
    const std::vector<Part> parts{
        {.kind = PartKind::down_rail,
         .sizes = {{Size::run, 2}, {Size::width, 0.05f}, {Size::height, 0.5f}, {Size::drop, 1}}},
        {.kind = PartKind::down_ledge,
         .sizes = {
             {Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}}};
    for (auto part : parts) {
        CAPTURE(name(part.kind));
        for (const float base : {0.f, 0.5f, 1 - 2 * touching}) {
            part.base = base;
            CHECK(size_problem(part).value_or("") == std::string(name(part.kind)) + " ends under the ground");
        }
        for (const float base : {1 - touching / 2, std::nextafter(1.f, 0.f), 1.f, 1.5f}) {
            part.base = base;
            CHECK_FALSE(size_problem(part));
        }
    }
}

TEST_CASE("Terrain refuses two lines in the same place") {
    auto part = terrain();
    part.grid.across = {0, 1, 1};
    CHECK(size_problem(part));
}

TEST_CASE("A part of several pieces is as long as its pieces together") {
    const auto size_of = [](PartKind kind, const Sizes &sizes) {
        const Part part{.kind = kind, .base = sizes[Size::drop], .sizes = sizes};
        REQUIRE(size_problem(part).value_or("") == "");
        return extent(part).half_extents() * 2;
    };
    const auto funbox = size_of(PartKind::funbox, {{Size::length, 3},
                                                   {Size::width, 6},
                                                   {Size::height, 1},
                                                   {Size::deck, 1},
                                                   {Size::deck_width, 2},
                                                   {Size::ledge_length, 5},
                                                   {Size::ledge_width, 0.5f},
                                                   {Size::ledge_height, 1.5f},
                                                   {Size::bench_length, 2},
                                                   {Size::bench_width, 1},
                                                   {Size::bench_height, 0.5f}});
    CHECK(funbox.x == Approx(4.5f));
    CHECK(funbox.y == Approx(6));
    const auto ledge = size_of(
        PartKind::down_ledge,
        {{Size::length, 3}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}});
    CHECK(ledge.x == Approx(5));
    CHECK(ledge.y == Approx(0.5f));
    const auto quarter = size_of(
        PartKind::quarter, {{Size::radius, 2}, {Size::height, 0.8f}, {Size::width, 3}, {Size::deck, 1}});
    CHECK(quarter.x == Approx(2.6f));
    CHECK(quarter.y == Approx(3));
}

TEST_CASE("Quarter turns are exact") {
    auto part = bank();
    part.place = {10, -3};
    const kinetra::Vec2 local{1.5f, 0.25f};
    for (const auto &[turn, expected] :
         {std::pair{0, kinetra::Vec2{11.5f, -2.75f}}, std::pair{2, kinetra::Vec2{9.75f, -1.5f}},
          std::pair{4, kinetra::Vec2{8.5f, -3.25f}}, std::pair{6, kinetra::Vec2{10.25f, -4.5f}}}) {
        CAPTURE(turn);
        part.turn = turn;
        const auto place = in_park(part, local);
        CHECK(place.x == expected.x);
        CHECK(place.y == expected.y);
    }
}

TEST_CASE("The top of a funbox is that of its highest piece, whichever it is") {
    const Part funbox{.kind = PartKind::funbox,
                      .base = 2,
                      .sizes = {{Size::length, 3},
                                {Size::width, 6},
                                {Size::height, 0.3f},
                                {Size::deck, 1},
                                {Size::deck_width, 2},
                                {Size::ledge_length, 5},
                                {Size::ledge_width, 0.5f},
                                {Size::ledge_height, 0.3f},
                                {Size::bench_length, 2},
                                {Size::bench_width, 1},
                                {Size::bench_height, 0.3f}}};
    for (const auto highest : {Size::height, Size::ledge_height, Size::bench_height}) {
        CAPTURE(name(highest));
        auto part = funbox;
        part.sizes[highest] = 1;
        REQUIRE_FALSE(size_problem(part));
        CHECK(top(part) == Approx(3));
    }
    auto without_ledge = funbox;
    without_ledge.sizes[Size::ledge_height] = 1;
    without_ledge.sizes[Size::ledge_length] = 0;
    REQUIRE_FALSE(size_problem(without_ledge));
    CHECK(top(without_ledge) == Approx(2.3f));
}

TEST_CASE("A funbox takes the place of each piece it has, at that piece's own size and height") {
    const Part funbox{.kind = PartKind::funbox,
                      .sizes = {{Size::length, 3},
                                {Size::width, 6},
                                {Size::height, 1},
                                {Size::deck, 1},
                                {Size::deck_width, 2},
                                {Size::ledge_length, 5},
                                {Size::ledge_width, 0.5f},
                                {Size::ledge_height, 1.5f},
                                {Size::bench_length, 2},
                                {Size::bench_width, 1},
                                {Size::bench_height, 0.4f}}};
    const auto found = pieces(funbox);
    REQUIRE(found.size() == 3);
    const std::vector<Piece> expected{{{{-0.75f, -3}, {2.25f, 3}}, 0, 1},
                                      {{{-1.25f, -2.5f}, {-0.75f, 2.5f}}, 0, 1.5f},
                                      {{{-2.25f, -1}, {-1.25f, 1}}, 0, 0.4f}};
    for (std::size_t at = 0; at < expected.size(); ++at) {
        CAPTURE(at);
        CHECK(kinetra::distance(found[at].box.min, expected[at].box.min) < 1e-5f);
        CHECK(kinetra::distance(found[at].box.max, expected[at].box.max) < 1e-5f);
        CHECK(found[at].bottom == expected[at].bottom);
        CHECK(found[at].top == expected[at].top);
    }
    for (const auto missing : {Size::ledge_length, Size::ledge_width, Size::ledge_height, Size::bench_length,
                               Size::bench_width, Size::bench_height}) {
        CAPTURE(name(missing));
        auto part = funbox;
        part.sizes[missing] = 0;
        REQUIRE_FALSE(size_problem(part));
        CHECK(places(part).size() == 2);
    }
}

TEST_CASE("Ground and terrain lie at the height of the park and cannot be raised") {
    auto grass = terrain();
    Part sand{
        .kind = PartKind::ground, .surface = Surface::sand, .sizes = {{Size::length, 4}, {Size::width, 4}}};
    for (auto *part : {&grass, &sand}) {
        CAPTURE(name(part->kind));
        CHECK_FALSE(size_problem(*part));
        part->base = 1;
        CHECK(size_problem(*part).value_or("") == std::string(name(part->kind)) + " cannot be raised");
    }
}
