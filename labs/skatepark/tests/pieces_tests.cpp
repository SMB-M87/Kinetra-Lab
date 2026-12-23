#include "hole_check.h"

#include <kinetra/simulation/rolling_body.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using doctest::Approx;

namespace {

Part first(PartKind kind) {
    const auto park = reference_park();
    const auto found = std::ranges::find(park, kind, &Part::kind);
    REQUIRE(found != park.end());
    return *found;
}

std::vector<Part> one_of_each() {
    std::vector<Part> parts;
    for (int kind = 0; kind < static_cast<int>(PartKind::count); ++kind)
        parts.push_back(first(static_cast<PartKind>(kind)));
    return parts;
}

float height_at(const kinetra::SolidScene &scene, kinetra::Vec2 at) {
    const auto hit = scene.cast({kinetra::at_height(at, over_everything), {0, 0, -1}}, 2 * over_everything);
    REQUIRE(hit);
    return hit->point().z;
}

}

TEST_CASE("Lines down over the reference park all hit a surface, and no wheel sinks in at a joint") {
    const auto park = reference_park();
    const auto grid = look_down_everywhere(park, 0.61f);
    CHECK(grid.sent > 5000);
    CHECK(grid.through == 0);
    CHECK(grid.low == 0);
    const auto scene = park_scene(park);
    const auto extent = park_extent(park);
    const float wheel = kinetra::RollingSettings{}.wheel_radius;
    int sunk = 0;
    for (const auto &part : park) {
        const auto box = box_of(footprint(part));
        for (int step = 0; step <= 40; ++step) {
            const float share = static_cast<float>(step) / 40;
            const auto along = kinetra::lerp(box.min, box.max, share);
            for (const auto at : {kinetra::Vec2{along.x, box.min.y}, kinetra::Vec2{along.x, box.max.y},
                                  kinetra::Vec2{box.min.x, along.y}, kinetra::Vec2{box.max.x, along.y}})
                if (inside(extent, at)) {
                    const auto hit = scene.scene.sweep(kinetra::at_height(at, over_everything),
                                                       kinetra::at_height(at, -over_everything), wheel);
                    if (!hit || over_everything - hit->distance < least_height(park, at) + wheel - 1e-2f)
                        ++sunk;
                }
        }
    }
    CHECK(sunk == 0);
}

TEST_CASE("The solids of every kind of part stay in the space the park gives it, in every turn") {
    for (auto part : one_of_each()) {
        CAPTURE(name(part.kind));
        for (part.turn = 0; part.turn < turns; ++part.turn) {
            CAPTURE(part.turn);
            const auto space = box_of(footprint(part));
            const auto shapes = solids(part);
            REQUIRE_FALSE(shapes.empty());
            float highest = -over_everything;
            const float beside = part.kind == PartKind::ground ? 1.5f * ground_spread : touching;
            for (const auto &[solid, surface] : shapes) {
                const auto box = kinetra::bounds(solid);
                CHECK(box.min.x > space.min.x - beside);
                CHECK(box.min.y > space.min.y - beside);
                CHECK(box.max.x < space.max.x + beside);
                CHECK(box.max.y < space.max.y + beside);
                CHECK(surface < Surface::count);
                highest = std::max(highest, box.max.z);
            }
            const float step =
                part.kind == PartKind::stairs ? part.sizes[Size::height] / part.sizes[Size::steps] : 0;
            CHECK(highest > top(part) - step - 1e-3f);
            CHECK(highest < top(part) - step + touching);
        }
    }
}

TEST_CASE("Every solid of the park knows the part it belongs to") {
    const auto park = reference_park();
    const auto scene = park_scene(park);
    REQUIRE(scene.parts.size() == park.size());
    std::size_t count = scene.land.size() + scene.around.size();
    for (std::size_t i = 0; i < park.size(); ++i) {
        CHECK(scene.parts[i].size() == solids(park[i]).size());
        for (const auto handle : scene.parts[i])
            CHECK(scene.scene.contains(handle));
        count += scene.parts[i].size();
    }
    CHECK(count == scene.scene.size());
}

TEST_CASE("A part has its height where its sizes say so") {
    const auto bowl = first(PartKind::bowl);
    const auto in_bowl = park_scene({bowl});
    const float lip = bowl.base + bowl.sizes[Size::height];
    CHECK(height_at(in_bowl.scene, in_park(bowl, {0, bowl.sizes[Size::basin_offset]})) ==
          Approx(lip - bowl.sizes[Size::radius]).epsilon(1e-3));
    CHECK(height_at(in_bowl.scene, in_park(bowl, extent(bowl).max - kinetra::Vec2{0.1f, 0.1f})) ==
          Approx(lip).epsilon(1e-3));

    const auto quarter = first(PartKind::quarter);
    const auto on_quarter = park_scene({quarter});
    const auto box = extent(quarter);
    CHECK(height_at(on_quarter.scene, in_park(quarter, {box.min.x + 0.05f, 0})) ==
          Approx(top(quarter)).epsilon(1e-3));
    CHECK(height_at(on_quarter.scene, in_park(quarter, {box.max.x - 0.05f, 0})) < quarter.base + 0.01f);

    const auto stairs = first(PartKind::stairs);
    const auto on_stairs = park_scene({stairs});
    const float steps = stairs.sizes[Size::steps], length = stairs.sizes[Size::length];
    for (int step = 0; step < static_cast<int>(steps); ++step) {
        CAPTURE(step);
        const float along = extent(stairs).min.x + length * (static_cast<float>(step) + 0.5f) / steps;
        const float up = stairs.sizes[Size::height] * (steps - 1 - static_cast<float>(step)) / steps;
        CHECK(height_at(on_stairs.scene, in_park(stairs, {along, 0})) ==
              Approx(stairs.base + up).epsilon(1e-3).scale(1));
    }
}

TEST_CASE("A speed bump of any allowed size can be built and is highest in its middle, at its height") {
    struct Bump {
        float length, height, radius, crest;
    };
    for (const auto [length, height, radius, crest] :
         {Bump{2.635f, 1.116f, 0.9f, 0.45f}, Bump{9.5377f, 0.3727f, 4.2075f, 0.111f},
          Bump{5.2122f, 0.185f, 3.635f, 0.0981f}, Bump{0.5f, 2, 10, 0.02f}, Bump{0.5f, 2, 0.1f, 2},
          Bump{10, 0.05f, 6.7827f, 0.02f}, Bump{10, 2, 0.1f, 0.02f}}) {
        CAPTURE(length);
        CAPTURE(height);
        CAPTURE(radius);
        const Part bump{.kind = PartKind::speed_bump,
                        .sizes = {{Size::length, length},
                                  {Size::width, 20},
                                  {Size::height, height},
                                  {Size::radius, radius},
                                  {Size::crest_radius, crest}}};
        REQUIRE_FALSE(build_problem(bump));
        const auto built = park_scene({bump});
        CHECK(height_at(built.scene, {0, 0}) == Approx(height).epsilon(1e-3));
        float highest = 0;
        for (int step = -50; step <= 50; ++step)
            highest =
                std::max(highest, height_at(built.scene, {length * static_cast<float>(step) / 101, 0.1f}));
        CHECK(highest <= height + 1e-3f);
    }
}

TEST_CASE(
    "A speed bump is as long, as wide and as round at its feet and its top as its sizes say, in every turn") {
    Part bump{.kind = PartKind::speed_bump,
              .sizes = {{Size::length, 4},
                        {Size::width, 2},
                        {Size::height, 0.5f},
                        {Size::radius, 1},
                        {Size::crest_radius, 0.4f}}};
    const auto sagitta = [](float radius, float aside) {
        return radius - std::sqrt(radius * radius - aside * aside);
    };
    for (bump.turn = 0; bump.turn < turns; ++bump.turn) {
        CAPTURE(bump.turn);
        const auto built = park_scene({bump});
        const auto along = heading(bump.turn), across = kinetra::perpendicular(along);
        for (const float way : {-1.f, 1.f}) {
            CAPTURE(way);
            const auto height = [&](float from_middle, float aside) {
                return height_at(built.scene, (along * from_middle + across * aside) * way);
            };
            CHECK(height(1.8f, 0.9f) == Approx(sagitta(1, 0.2f)).epsilon(1e-3).scale(1));
            CHECK(height(0.08f, 0.9f) == Approx(0.5f - sagitta(0.4f, 0.08f)).epsilon(1e-3).scale(1));
            CHECK(height(2.01f, 0) == Approx(-land_below).epsilon(1e-3).scale(1));
            CHECK(height(0, 1.01f) == Approx(-land_below).epsilon(1e-3).scale(1));
        }
    }
}

TEST_CASE(
    "A speed bump at the limits of its sizes only goes down from its middle, and a wheel never sinks in") {
    const auto limits = size_limits(PartKind::speed_bump);
    const float wheel = kinetra::RollingSettings{}.wheel_radius;
    for (unsigned choice = 0; choice < 1u << limits.size(); ++choice) {
        Part bump{.kind = PartKind::speed_bump, .surface = Surface::wood};
        for (std::size_t each = 0; each < limits.size(); ++each)
            bump.sizes[limits[each].size] =
                (choice >> each & 1u) != 0 ? limits[each].maximum : limits[each].minimum;
        bump.sizes[Size::crest_radius] = std::min(bump.sizes[Size::crest_radius], bump.sizes[Size::height]);
        CAPTURE(choice);
        REQUIRE_FALSE(size_problem(bump));
        REQUIRE_FALSE(build_problem(bump));
        CHECK(std::ranges::all_of(solids(bump),
                                  [](const PartSolid &each) { return each.surface == Surface::wood; }));
        const auto built = park_scene({bump});
        const auto axle = [&](float at) {
            const auto hit = built.scene.sweep({at, 0, over_everything}, {at, 0, -over_everything}, wheel);
            REQUIRE(hit);
            return over_everything - hit->distance;
        };
        const float half = bump.sizes[Size::length] / 2;
        float before = axle(0);
        CHECK(before >= bump.sizes[Size::height] + wheel - 1e-3f);
        int rises = 0, sunk = 0, uneven = 0;
        for (int step = 1; step <= 50; ++step) {
            const float at = half * static_cast<float>(step) / 51;
            const float there = axle(at);
            rises += there > before + 1e-3f;
            sunk += there < wheel - 1e-3f;
            uneven += std::abs(there - axle(-at)) > 1e-3f;
            before = there;
        }
        CHECK(rises == 0);
        CHECK(sunk == 0);
        CHECK(uneven == 0);
    }
}

TEST_CASE("The posts of a rail stand evenly from one end to the other, no further apart than allowed") {
    for (const auto kind : {PartKind::square_rail, PartKind::round_rail})
        for (const float length : {1.f, 3.f, 7.5f}) {
            CAPTURE(name(kind));
            CAPTURE(length);
            const float width = 0.06f;
            const Part rail{.kind = kind,
                            .sizes = {{Size::length, length}, {Size::width, width}, {Size::height, 0.5f}}};
            std::vector<float> posts;
            for (const auto &[solid, surface] : solids(rail)) {
                const auto box = kinetra::bounds(solid);
                if (box.min.z < touching)
                    posts.push_back((box.min.x + box.max.x) / 2);
            }
            std::ranges::sort(posts);
            REQUIRE(posts.size() >= 2);
            CHECK(posts.front() == Approx(width - length / 2).epsilon(1e-3).scale(1));
            CHECK(posts.back() == Approx(length / 2 - width).epsilon(1e-3).scale(1));
            const float apart = (length - 2 * width) / static_cast<float>(posts.size() - 1);
            CHECK(apart <= post_spacing);
            for (std::size_t post = 1; post < posts.size(); ++post)
                CHECK(posts[post] - posts[post - 1] == Approx(apart).epsilon(1e-3).scale(1));
        }
}

TEST_CASE("The coping of a bowl goes all the way round each corner") {
    auto bowl = first(PartKind::bowl);
    bowl.place = {};
    bowl.base = 0;
    bowl.turn = 0;
    const auto built = park_scene({bowl});
    const kinetra::Vec2 flat{bowl.sizes[Size::basin_length] / 2, bowl.sizes[Size::basin_width] / 2};
    const float around = bowl.sizes[Size::radius] + coping_radius - coping_rise;
    for (const float ahead : {-1.f, 1.f})
        for (const float aside : {-1.f, 1.f})
            for (const float degrees : {1.f, 30.f, 45.f, 60.f, 89.f}) {
                CAPTURE(ahead);
                CAPTURE(aside);
                CAPTURE(degrees);
                const auto out = kinetra::unit_vector(degrees * kinetra::quarter_turn / 90) * around;
                const kinetra::Vec2 at{ahead * (flat.x + out.x),
                                       bowl.sizes[Size::basin_offset] + aside * (flat.y + out.y)};
                CHECK(height_at(built.scene, at) ==
                      Approx(bowl.sizes[Size::height] + coping_rise).epsilon(1e-3).scale(1));
            }
}
