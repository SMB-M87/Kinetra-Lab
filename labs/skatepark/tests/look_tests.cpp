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
#include <optional>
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

struct Box {
    Vec3 least{1e9f, 1e9f, 1e9f}, most{-1e9f, -1e9f, -1e9f};

    void add(Vec3 at) {
        least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
        most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
    }
};

std::vector<kinetra::Mural> murals_in_part(const skatepark::Part &part) {
    std::vector<kinetra::Mural> found;
    const auto own = skatepark::pose(part);
    const kinetra::Pose turned{{}, own.rotation};
    const skatepark::ParkModel model({part});
    for (const auto &piece : model.pieces())
        if (auto mural = piece.surface.mural) {
            mural->center = kinetra::to_local(own, kinetra::to_world(piece.pose, mural->center));
            mural->across = kinetra::to_local(turned, kinetra::rotated(mural->across, piece.pose.rotation));
            mural->up = kinetra::to_local(turned, kinetra::rotated(mural->up, piece.pose.rotation));
            found.push_back(*mural);
        }
    return found;
}

Art art_of(const kinetra::Mural &mural) {
    for (const auto art : arts()) {
        const auto canvas = skatepark::canvas(art);
        if (std::abs(mural.image_corner.x * skatepark::mural_pixels - static_cast<float>(canvas.left)) <
                0.5f &&
            std::abs(mural.image_corner.y * skatepark::mural_pixels - static_cast<float>(canvas.top)) < 0.5f)
            return art;
    }
    return Art::count;
}

std::set<Art> arts_on(const skatepark::Part &part) {
    std::set<Art> found;
    for (const auto &mural : murals_in_part(part))
        found.insert(art_of(mural));
    return found;
}

bool has_room(const skatepark::Part &ground) {
    const auto half = skatepark::extent(ground).half_extents();
    return 2 * std::min(half.x, half.y) >= skatepark::look::disc_room;
}

kinetra::LitPiece colored(const std::vector<kinetra::LitPiece> &pieces, kinetra::Color color) {
    const auto found = std::ranges::find_if(pieces, [&](const auto &piece) {
        const auto &own = piece.surface.color;
        return own.r == color.r && own.g == color.g && own.b == color.b;
    });
    REQUIRE(found != pieces.end());
    return *found;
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
    for (const auto &piece : model.pieces()) {
        if (!piece.surface.mural)
            continue;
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
}

TEST_CASE("Every kind of part carries its own murals, and the coping of quarters and bowls is worn") {
    using skatepark::PartKind;
    using Arts = std::set<Art>;
    const Arts none{}, wide{Art::ribbon}, edges{Art::wax, Art::blocks};
    std::set<PartKind> kinds;
    for (const auto &part : skatepark::reference_park()) {
        CAPTURE(static_cast<int>(part.kind));
        kinds.insert(part.kind);
        const bool is_wide = part.sizes[skatepark::Size::width] > 3 * part.sizes[skatepark::Size::height];
        const auto carried = arts_on(part);
        switch (part.kind) {
        case PartKind::quarter:
            CHECK(carried == Arts{is_wide ? Art::ribbon : Art::sunburst, Art::worn_paint});
            break;
        case PartKind::bank:
            CHECK(carried == (is_wide ? wide : Arts{Art::chevrons}));
            break;
        case PartKind::bowl:
            CHECK(carried == Arts{Art::bowl, Art::worn_paint});
            CHECK(std::ranges::count(murals_in_part(part), Art::worn_paint, art_of) == 4);
            break;
        case PartKind::kicker:
            CHECK(carried == Arts{Art::chevrons});
            break;
        case PartKind::ledge:
        case PartKind::pad:
        case PartKind::funbox:
            CHECK(carried == edges);
            break;
        case PartKind::ground:
            CHECK(carried ==
                  (part.surface == skatepark::Surface::asphalt && has_room(part) ? Arts{Art::disc} : none));
            break;
        default:
            CHECK(carried == none);
        }
    }
    for (const auto kind : {PartKind::quarter, PartKind::bank, PartKind::bowl, PartKind::kicker,
                            PartKind::ledge, PartKind::pad, PartKind::funbox, PartKind::ground})
        CHECK(kinds.contains(kind));
}

TEST_CASE("Only the coping of a quarter is worn, whatever the quarter is made of") {
    for (const auto surface :
         {skatepark::Surface::concrete, skatepark::Surface::wood, skatepark::Surface::metal}) {
        CAPTURE(static_cast<int>(surface));
        for (auto part : skatepark::reference_park()) {
            if (part.kind != skatepark::PartKind::quarter)
                continue;
            part.surface = surface;
            const auto murals = murals_in_part(part);
            CHECK(std::ranges::count(murals, Art::worn_paint, art_of) == 1);
        }
    }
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

TEST_CASE("The device alone never lowers the detail, and the full detail is the engine's own picture") {
    skatepark::Appearance phone;
    phone.suit(kinetra::Device::touch);
    CHECK(phone.detail.level() == skatepark::DetailLevel::full);
    kinetra::LitScene scene;
    skatepark::dress(scene, phone);
    CHECK(scene.resolution.scale == kinetra::Resolution{}.scale);
    CHECK(scene.resolution.samples == kinetra::Resolution{}.samples);
}

TEST_CASE("Every tree and house stands on the land itself, however the terrain lies") {
    std::vector<skatepark::Park> all = parks();
    all.emplace_back();
    for (int turn = 1; turn < skatepark::turns; ++turn) {
        auto park = skatepark::reference_park();
        park.front().turn = turn;
        REQUIRE(park.front().kind == skatepark::PartKind::terrain);
        all.push_back({park.front()});
        REQUIRE(skatepark::park_problems(all.back()).empty());
    }
    for (std::size_t which = 0; which < all.size(); ++which) {
        CAPTURE(which);
        kinetra::SolidScene land;
        for (auto &each : skatepark::land_around(all[which]))
            land.insert(std::move(each));
        float furthest_off = 0;
        const auto stands = [&](Vec3 foot) {
            const auto hit = land.cast({foot + Vec3{0, 0, 50}, {0, 0, -1}}, 100);
            REQUIRE(hit);
            furthest_off = std::max(furthest_off, std::abs(hit->point().z - foot.z));
        };
        const auto around = skatepark::surroundings(all[which]);
        for (const auto &tree : around.trees)
            stands(tree.foot);
        for (const auto &house : around.houses)
            stands(kinetra::to_world(house.pose, {0, 0, -house.half.z}));
        CHECK(furthest_off < 0.01f);
    }
}

TEST_CASE("The trunks and walls that are drawn are the ones a rider hits") {
    const auto around = skatepark::surroundings({skatepark::testing::ground(20, 60)});
    const auto pieces = skatepark::SurroundingsModel(around).pieces(skatepark::look::Hour::noon);
    kinetra::SolidScene scene;
    std::vector<kinetra::SolidHandle> handles;
    for (auto &each : skatepark::solids(around))
        handles.push_back(scene.insert(std::move(each)));
    REQUIRE(handles.size() == around.trees.size() + around.houses.size());
    std::set<std::size_t> drawn;
    std::size_t astray = 0;
    for (const auto color : {skatepark::look::bark, skatepark::look::walls})
        for (const auto &vertex : colored(pieces, color).mesh->mesh().vertices) {
            const auto near = scene.nearest(vertex.position, 0.02f);
            if (near && std::abs(near->surface.distance) < 0.02f)
                drawn.insert(
                    static_cast<std::size_t>(std::ranges::find(handles, near->solid) - handles.begin()));
            else
                ++astray;
        }
    CHECK(astray == 0);
    CHECK(drawn.size() == handles.size());
}

TEST_CASE("A rider who leaves the park is stopped by a trunk and by a wall, and rolls on beside a tree") {
    const skatepark::Park park{skatepark::testing::ground(4, 4)};
    const auto around = skatepark::surroundings(park);
    const auto end_of = [&](kinetra::Vec2 from, int turn) {
        skatepark::testing::Ride ride(park, {.place = from, .turn = turn});
        ride.roll(6);
        ride.go(1.5f);
        return kinetra::dot(ride.at() - from, skatepark::heading(turn));
    };
    const auto &tree = around.trees.front();
    const kinetra::Vec2 foot{tree.foot.x, tree.foot.y};
    CHECK(end_of(foot - kinetra::Vec2{3, 0}, 0) < 3);
    CHECK(end_of(foot - kinetra::Vec2{3, 1.5f}, 0) > 4);
    const auto &house = around.houses.front();
    const kinetra::Vec2 middle{house.pose.position.x, house.pose.position.y};
    REQUIRE(house.half.y < house.half.x);
    const float to_wall = house.half.y + 3;
    CHECK(end_of(middle + kinetra::Vec2{0, to_wall}, 6) < 3);
}

TEST_CASE("A mural turns and rises with its part, faces out of it and stands the right way up") {
    std::set<skatepark::PartKind> kinds;
    for (auto part : skatepark::reference_park()) {
        const bool ground = part.kind == skatepark::PartKind::ground;
        if (part.kind == skatepark::PartKind::terrain || !kinds.insert(part.kind).second)
            continue;
        part.turn = 0;
        part.base = 0;
        const auto straight = murals_in_part(part);
        for (int turn = 1; turn < skatepark::turns; ++turn) {
            CAPTURE(static_cast<int>(part.kind));
            CAPTURE(turn);
            part.turn = turn;
            part.base = ground ? 0 : 1.5f;
            const auto turned = murals_in_part(part);
            REQUIRE(turned.size() == straight.size());
            for (std::size_t i = 0; i < turned.size(); ++i) {
                CHECK(kinetra::length(turned[i].center - straight[i].center) < 0.001f);
                CHECK(kinetra::length(turned[i].across - straight[i].across) < 0.001f);
                CHECK(kinetra::length(turned[i].up - straight[i].up) < 0.001f);
            }
        }
        for (const auto &mural : straight) {
            CHECK(kinetra::cross(mural.across, mural.up).z > -0.001f);
            CHECK(mural.up.z > -0.001f);
        }
    }
    CHECK(kinds.contains(skatepark::PartKind::quarter));
    CHECK(kinds.contains(skatepark::PartKind::ledge));
}

TEST_CASE("A choice made before a second device comes stays the rider's") {
    skatepark::Appearance rider;
    rider.suit(kinetra::Device::touch);
    rider.shadows = skatepark::ShadowDetail::full;
    rider.hour = skatepark::look::Hour::morning;
    for (const auto device : {kinetra::Device::mouse, kinetra::Device::none, kinetra::Device::touch}) {
        rider.suit(device);
        CHECK(rider.shadows == skatepark::ShadowDetail::full);
        CHECK(rider.hour == skatepark::look::Hour::morning);
        CHECK_FALSE(rider.fine_grain);
    }
}

TEST_CASE("The grain of every rail and coping runs along its length, down a slope too") {
    std::set<skatepark::PartKind> kinds;
    for (const auto &part : skatepark::reference_park()) {
        const bool rail = part.kind == skatepark::PartKind::square_rail ||
                          part.kind == skatepark::PartKind::round_rail ||
                          part.kind == skatepark::PartKind::down_rail;
        if (!rail && part.kind != skatepark::PartKind::quarter)
            continue;
        CAPTURE(static_cast<int>(part.kind));
        const skatepark::ParkModel model({part});
        Vec3 longest{};
        for (const auto &piece : model.pieces()) {
            if (piece.surface.material != kinetra::Material::metal)
                continue;
            for (const auto &one : piece.mesh->mesh().vertices)
                for (const auto &other : piece.mesh->mesh().vertices)
                    if (kinetra::length(one.position - other.position) > kinetra::length(longest))
                        longest = one.position - other.position;
        }
        REQUIRE(kinetra::length(longest) > 1);
        kinds.insert(part.kind);
        CHECK(std::abs(kinetra::normalized(longest).x) > 0.99f);
    }
    CHECK(kinds.size() == 4);
}
