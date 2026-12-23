#include "hole_check.h"

#include <kinetra/simulation/rolling_body.h>

#include <doctest/doctest.h>

#include <algorithm>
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
