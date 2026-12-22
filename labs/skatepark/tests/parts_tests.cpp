#include "skatepark/parts.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <limits>
#include <set>
#include <string>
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
