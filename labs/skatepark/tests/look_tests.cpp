#include "ride_helpers.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/appearance.h"
#include "skatepark/presentation/murals.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/surroundings_model.h"
#include "skatepark/surroundings.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <set>
#include <vector>

using kinetra::Vec3;
using skatepark::Art;

namespace {

std::vector<Art> arts() {
    std::vector<Art> all;
    for (std::size_t each = 0; each < static_cast<std::size_t>(Art::count); ++each)
        all.push_back(static_cast<Art>(each));
    return all;
}

std::vector<skatepark::Park> parks() {
    return {skatepark::reference_park(),
            {skatepark::testing::ground(4, 4)},
            {skatepark::testing::ground(200, 200)},
            {skatepark::testing::ground(4, 200)}};
}

}

TEST_CASE("The parts of the mural image lie inside it, off each other and on its small levels' cells") {
    constexpr int cell = 64;
    for (const auto one : arts()) {
        const auto a = skatepark::canvas(one);
        CAPTURE(static_cast<int>(one));
        for (const int edge : {a.left, a.top, a.width, a.height})
            CHECK(edge % cell == 0);
        CHECK(a.left + a.width <= skatepark::mural_pixels);
        CHECK(a.top + a.height <= skatepark::mural_pixels);
        for (const auto other : arts()) {
            const auto b = skatepark::canvas(other);
            if (one != other)
                CHECK((a.left + a.width <= b.left || b.left + b.width <= a.left ||
                       a.top + a.height <= b.top || b.top + b.height <= a.top));
        }
    }
}

TEST_CASE("Every painting shows something, and never more than a color holds") {
    for (const auto art : arts()) {
        CAPTURE(static_cast<int>(art));
        const auto place = skatepark::canvas(art);
        const float wide = static_cast<float>(place.width) / static_cast<float>(place.height);
        float least = 9, most = -9, strongest = 0;
        for (int row = 0; row < 40; ++row)
            for (int column = 0; column < 160; ++column) {
                const auto color = skatepark::painted(art, {wide * (static_cast<float>(column) + 0.5f) / 160,
                                                            (static_cast<float>(row) + 0.5f) / 40});
                for (const float value : {color.r, color.g, color.b, color.a}) {
                    CHECK(value >= 0);
                    CHECK(value <= 1);
                }
                least = std::min(least, color.a * (color.r + color.g + color.b));
                most = std::max(most, color.a * (color.r + color.g + color.b));
                strongest = std::max(strongest, color.a);
            }
        CHECK(strongest > 0.5f);
        CHECK(most - least > 0.15f);
    }
}

TEST_CASE("Every mural of the park lies on the piece that carries it") {
    const skatepark::ParkModel model(skatepark::reference_park());
    std::size_t murals = 0;
    for (const auto &piece : model.pieces()) {
        if (!piece.surface.mural)
            continue;
        ++murals;
        const auto &mural = *piece.surface.mural;
        const Vec3 out = kinetra::normalized(kinetra::cross(mural.across, mural.up));
        const auto within = [](Vec3 off, Vec3 side) {
            return std::abs(kinetra::dot(off, side)) <= kinetra::dot(side, side) * 0.8f;
        };
        const bool seen = std::ranges::any_of(piece.mesh->mesh().vertices, [&](const auto &vertex) {
            const Vec3 off = vertex.position - mural.center;
            return within(off, mural.across) && within(off, mural.up) &&
                   std::abs(kinetra::dot(off, out)) <= mural.depth && kinetra::dot(vertex.normal, out) > 0.2f;
        });
        if (piece.surface.material != kinetra::Material::asphalt)
            CHECK(seen);
    }
    CHECK(murals > 30);
}

TEST_CASE("The grain of a rail runs along it, in every turn") {
    for (int turn = 0; turn < skatepark::turns; ++turn)
        for (auto part : skatepark::reference_park()) {
            if (part.kind != skatepark::PartKind::square_rail && part.kind != skatepark::PartKind::round_rail)
                continue;
            part.turn = turn;
            CAPTURE(turn);
            const auto rail = skatepark::ParkModel({part}).pieces().front();
            CHECK(rail.surface.material == kinetra::Material::metal);
            const Vec3 along = kinetra::rotated({1, 0, 0}, rail.pose.rotation);
            CHECK(std::abs(kinetra::dot(along, kinetra::at_height(skatepark::heading(turn), 0))) > 0.999f);
        }
}

TEST_CASE("Trees and houses stand on flat land around any park, the same ones each time") {
    for (const auto &park : parks()) {
        const auto extent = skatepark::park_extent(park);
        const auto around = skatepark::surroundings(park), again = skatepark::surroundings(park);
        REQUIRE(around.trees.size() == again.trees.size());
        CHECK(around.trees.size() > 50);
        CHECK(around.houses.size() > 8);
        const auto clear = extent.expanded({skatepark::land_slopes_out, skatepark::land_slopes_out});
        const auto outside = [&](Vec3 at, float room) {
            return at.x < clear.min.x - room || at.x > clear.max.x + room || at.y < clear.min.y - room ||
                   at.y > clear.max.y + room;
        };
        for (std::size_t i = 0; i < around.trees.size(); ++i) {
            CHECK(around.trees[i].foot == again.trees[i].foot);
            CHECK(outside(around.trees[i].foot, 0));
            CHECK(around.trees[i].foot.z == -skatepark::land_below);
        }
        for (const auto &house : around.houses) {
            CHECK(outside(house.pose.position, std::max(house.half.x, house.half.y)));
            CHECK(house.pose.position.z - house.half.z == doctest::Approx(-skatepark::land_below));
        }
        const auto place = skatepark::park_scene(park);
        CHECK(place.around.size() == around.trees.size() + around.houses.size());
        const auto &tree = around.trees.front();
        CHECK(place.scene.cast({tree.foot + Vec3{3, 0, 1}, {-1, 0, 0}}, 3));
    }
}

TEST_CASE("Trees and houses reach wider than the haze, so the park keeps the shadow map to itself") {
    for (const auto &park : parks()) {
        const skatepark::SurroundingsModel model(skatepark::surroundings(park));
        CHECK(model.triangles() < 15000);
        for (const auto &piece : model.pieces(skatepark::look::Hour::noon)) {
            Vec3 least{1e9f, 1e9f, 1e9f}, most = -least;
            for (const auto &vertex : piece.mesh->mesh().vertices) {
                const Vec3 at = vertex.position;
                least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
                most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
            }
            CHECK(std::max(most.x - least.x, most.y - least.y) > skatepark::look::haze_full);
        }
    }
}

TEST_CASE("Each hour has its own sun above the horizon, and only the evening lights the windows") {
    using skatepark::look::Hour;
    std::set<float> heights;
    for (const auto hour : {Hour::morning, Hour::noon, Hour::afternoon, Hour::evening}) {
        const auto light = skatepark::daylight(hour);
        const float height = kinetra::normalized(light.toward_sun).z;
        CHECK(height > 0.2f);
        heights.insert(height);
        const bool lit = skatepark::look::sky(hour).windows.r > 1;
        CHECK(lit == (hour == Hour::evening));
    }
    CHECK(heights.size() == 4);
    CHECK(kinetra::normalized(skatepark::daylight(Hour::noon).toward_sun).z == *heights.rbegin());
}

TEST_CASE("Only the first device decides how the park starts") {
    skatepark::Appearance phone;
    phone.suit(kinetra::Device::none);
    CHECK(phone.fine_grain);
    phone.suit(kinetra::Device::touch);
    CHECK_FALSE(phone.fine_grain);
    CHECK(phone.shadows == skatepark::ShadowDetail::half);
    phone.fine_grain = true;
    phone.suit(kinetra::Device::touch);
    CHECK(phone.fine_grain);
    skatepark::Appearance desktop;
    desktop.suit(kinetra::Device::mouse);
    desktop.suit(kinetra::Device::touch);
    CHECK(desktop.fine_grain);
    CHECK(desktop.shadows == skatepark::ShadowDetail::full);
}
