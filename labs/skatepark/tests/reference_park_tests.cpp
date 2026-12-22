#include "skatepark/park.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>
#include <vector>

using namespace skatepark;
using doctest::Approx;

namespace {

std::vector<Part> of_kind(PartKind kind) {
    std::vector<Part> found;
    std::ranges::copy_if(reference_park(), std::back_inserter(found),
                         [kind](const Part &part) { return part.kind == kind; });
    return found;
}

float grass_at(const HeightGrid &grid, float x, float y) {
    const auto column = std::ranges::find(grid.across, x), row = std::ranges::find(grid.along, y);
    REQUIRE(column != grid.across.end());
    REQUIRE(row != grid.along.end());
    return grid.at(static_cast<std::size_t>(column - grid.across.begin()),
                   static_cast<std::size_t>(row - grid.along.begin()));
}

}

TEST_CASE("The reference park has no part of a wrong size, in another part or on nothing") {
    for (const auto &problem : park_problems(reference_park()))
        FAIL_CHECK("part " << problem.part << ": " << problem.text);
}

TEST_CASE("The reference park holds every kind of part, as often as the reference") {
    const std::vector<std::pair<PartKind, std::size_t>> expected{
        {PartKind::bowl, 1},        {PartKind::platform, 1},   {PartKind::terrain, 1},
        {PartKind::ground, 3},      {PartKind::bank, 5},       {PartKind::kicker, 1},
        {PartKind::funbox, 1},      {PartKind::quarter, 5},    {PartKind::pad, 2},
        {PartKind::ledge, 4},       {PartKind::down_ledge, 1}, {PartKind::stairs, 1},
        {PartKind::square_rail, 1}, {PartKind::round_rail, 1}, {PartKind::down_rail, 1},
        {PartKind::speed_bump, 1}};
    CHECK(expected.size() == static_cast<std::size_t>(PartKind::count));
    std::size_t total = 0;
    for (const auto &[kind, count] : expected) {
        CAPTURE(name(kind));
        CHECK(of_kind(kind).size() == count);
        total += count;
    }
    CHECK(reference_park().size() == total);
}

TEST_CASE("The ground of the reference park is two areas of asphalt and one of sand") {
    const auto grounds = of_kind(PartKind::ground);
    CHECK(std::ranges::count(grounds, Surface::asphalt, &Part::surface) == 2);
    CHECK(std::ranges::count(grounds, Surface::sand, &Part::surface) == 1);
}

TEST_CASE("The bowl, its quarters and the platform meet at one height each") {
    const auto bowl = of_kind(PartKind::bowl).front();
    const auto platform = of_kind(PartKind::platform).front();
    CHECK(top(bowl) == Approx(2.7f));
    CHECK(bowl.sizes[Size::radius] == Approx(1.8f));
    CHECK(top(platform) == Approx(1.35f));
    int beside_the_bowl = 0;
    for (const auto &part : reference_park())
        if ((part.kind == PartKind::quarter || part.kind == PartKind::bank) && part.base > 0) {
            ++beside_the_bowl;
            CHECK(part.base == Approx(top(platform)));
            CHECK(top(part) == Approx(top(bowl)));
            CHECK(in_park(part, {extent(part).min.x, 0}).y ==
                  Approx(in_park(bowl, {0, extent(bowl).min.y}).y));
        }
    CHECK(beside_the_bowl == 3);
}

TEST_CASE("The stairs keep the reference's length and height in eight steps of 0.17 m") {
    const auto stairs = of_kind(PartKind::stairs).front();
    CHECK(stairs.sizes[Size::steps] == 8);
    CHECK(stairs.sizes[Size::length] == Approx(2.34f));
    CHECK(stairs.sizes[Size::height] / stairs.sizes[Size::steps] == Approx(0.169f).epsilon(0.01));
}

TEST_CASE("The grass meets the bowl's deck and the asphalt without a step") {
    const auto grid = of_kind(PartKind::terrain).front().grid;
    for (const float x : {-8.55f, -8.37f, 8.37f, 8.55f})
        CHECK(grass_at(grid, x, 7.2f) == Approx(2.7f));
    CHECK(grass_at(grid, -8.55f, -12.24f) == Approx(1.35f));
    CHECK(grass_at(grid, 8.55f, -12.24f) == Approx(1.35f));
    for (const float x : {-18.225f, -13.725f, -8.55f, 8.55f})
        CHECK(grass_at(grid, x, -46.98f) == 0);
    CHECK(grass_at(grid, -18.225f, -14.58f) == 0);
}

TEST_CASE("Wherever the grass of the reference park sinks, another part covers the hole") {
    const auto park = reference_park();
    const auto terrain = of_kind(PartKind::terrain).front();
    const auto &grid = terrain.grid;
    constexpr int samples = 10;
    int sunk = 0, open = 0;
    for (std::size_t row = 0; row + 1 < grid.along.size(); ++row)
        for (std::size_t column = 0; column + 1 < grid.across.size(); ++column)
            for (int i = 0; i < samples * samples; ++i) {
                const int line = i / samples;
                const float u = (static_cast<float>(i % samples) + 0.5f) / samples;
                const float v = (static_cast<float>(line) + 0.5f) / samples;
                const auto between = [](float a, float b, float share) { return a + (b - a) * share; };
                const float height =
                    between(between(grid.at(column, row), grid.at(column + 1, row), u),
                            between(grid.at(column, row + 1), grid.at(column + 1, row + 1), u), v);
                if (height >= 0)
                    continue;
                ++sunk;
                const kinetra::Vec2 place{between(grid.across[column], grid.across[column + 1], u),
                                          between(grid.along[row], grid.along[row + 1], v)};
                const bool covered = std::ranges::any_of(park, [&](const Part &part) {
                    const auto shape = footprint(part);
                    const auto corners = shape.core();
                    const kinetra::Aabb box{
                        {std::min(corners[0].x, corners[2].x), std::min(corners[0].y, corners[2].y)},
                        {std::max(corners[0].x, corners[2].x), std::max(corners[0].y, corners[2].y)}};
                    return part.kind != PartKind::terrain && place.x >= box.min.x && place.x <= box.max.x &&
                           place.y >= box.min.y && place.y <= box.max.y;
                });
                open += !covered;
            }
    CHECK(sunk > 0);
    CHECK(open == 0);
}
