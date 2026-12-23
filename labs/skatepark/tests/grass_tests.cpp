#include "build_helpers.h"

#include "skatepark/grass.h"
#include "skatepark/offers.h"
#include "skatepark/pieces.h"

#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <random>
#include <string>

using kinetra::Vec2;
using skatepark::Builder;
using skatepark::Part;
using skatepark::PartKind;
using skatepark::Size;

namespace {

const std::string reason = "the grass is higher here";

Part ledge(Vec2 place) {
    return {.kind = PartKind::ledge,
            .place = place,
            .sizes = {{Size::length, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}}};
}

class Grass {
  public:
    explicit Grass(const skatepark::Park &park) {
        for (auto &each : skatepark::land_around(park))
            scene_.insert(std::move(each));
        const auto terrain = std::ranges::find(park, PartKind::terrain, &Part::kind);
        for (auto &each : skatepark::solids(*terrain))
            scene_.insert(std::move(each.solid));
    }
    float height(Vec2 at) const {
        const auto hit = scene_.cast({kinetra::at_height(at, 50), {0, 0, -1}}, 100);
        REQUIRE(hit.has_value());
        return hit->point().z;
    }

  private:
    kinetra::SolidScene scene_;
};

}

TEST_CASE("The builder refuses a place where the grass stands above the part's foot, and says so") {
    Builder builder(skatepark::reference_park());
    const auto refused = builder.place(ledge({15, 0}));
    CHECK(refused.refusal == reason);
    CHECK_FALSE(refused.in_the_way.has_value());
    CHECK(builder.park() == skatepark::reference_park());
    CHECK_FALSE(builder.can_undo());
    CHECK(builder.place(ledge({3, -25})).allowed());
    const auto placed = builder.park().size() - 1;
    CHECK(builder.move(placed, {15, 0}).refusal == reason);
    CHECK(builder.move(placed, {3, -26}).allowed());
}

TEST_CASE("A turn that brings a part under the grass is refused") {
    skatepark::Park park{
        {.kind = PartKind::terrain,
         .surface = skatepark::Surface::grass,
         .grid = {.across = {-10, 1, 1.5f, 10}, .along = {-10, 10}, .heights = {0, 0, 1, 1, 0, 0, 1, 1}}}};
    Builder builder(park);
    auto part = ledge({0.5f, 0});
    part.turn = 2;
    REQUIRE(builder.place(part).allowed());
    CHECK(builder.turn(1, 2).refusal == reason);
    CHECK(builder.park()[1].turn == 2);
    CHECK(builder.turn(1, 4).allowed());
    part.sizes[Size::length] = 1;
    CHECK(skatepark::under_the_grass(park, ledge({0.5f, 0})));
    CHECK_FALSE(skatepark::under_the_grass(park, part));
}

TEST_CASE("The grass itself is not moved or turned over a part that stood free") {
    const skatepark::Park park{
        {.kind = PartKind::terrain,
         .surface = skatepark::Surface::grass,
         .grid = {.across = {-10, 1, 1.5f, 10}, .along = {-10, 10}, .heights = {0, 0, 1, 1, 0, 0, 1, 1}}},
        ledge({-3, 0}),
        ledge({5, 0})};
    Builder builder(park);
    CHECK(builder.move(0, {-6, 0}).refusal == reason);
    CHECK(builder.turn(0, 4).refusal == reason);
    CHECK(builder.move(0, {0, 2}).allowed());
    CHECK(builder.move(0, {1, 2}).allowed());
}

TEST_CASE("Every sunk part of the reference park stays, may be removed and comes back") {
    const auto park = skatepark::reference_park();
    std::size_t sunk = 0;
    for (std::size_t at = 0; at < park.size(); ++at) {
        if (!skatepark::under_the_grass(park, park[at]))
            continue;
        CAPTURE(at);
        ++sunk;
        Builder builder(park);
        CHECK(builder.move(at, park[at].place).allowed());
        CHECK_FALSE(builder.can_undo());
        builder.remove(at);
        CHECK(builder.undo());
        CHECK(builder.park() == park);
    }
    CHECK(sunk > 0);
    CHECK(skatepark::park_problems(park).empty());
}

TEST_CASE("A sunk part can be moved to a good place, and only undo puts it back in the grass") {
    auto park = skatepark::reference_park();
    park.push_back(ledge({15, 0}));
    REQUIRE(skatepark::park_problems(park).empty());
    Builder builder(park);
    const auto sunk = park.size() - 1;
    CHECK(builder.try_move(sunk, {15.5f, 0}).refusal == reason);
    CHECK(builder.move(sunk, {3, -25}).allowed());
    CHECK(builder.move(sunk, {15, 0}).refusal == reason);
    CHECK(builder.undo());
    CHECK(builder.park() == park);
}

TEST_CASE("What the builder says about the grass is what a ray down on it finds, for every part on offer" *
          doctest::test_suite("long")) {
    const auto park = skatepark::reference_park();
    const Grass grass(park);
    std::mt19937 random{11};
    const auto offers = skatepark::parts_on_offer();
    constexpr int steps = 24;
    constexpr float clear = 0.03f, near_edge = 0.03f;
    int under = 0, free = 0;
    for (int round = 0; round < 1200; ++round) {
        auto part =
            offers[static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(offers.size())))];
        part.place = {kinetra::uniform_between(random, -26, 26), kinetra::uniform_between(random, -60, 24)};
        part.turn = kinetra::uniform_index(random, skatepark::turns);
        if (part.sizes[Size::drop] > 0)
            part.base = part.sizes[Size::drop];
        const bool told = skatepark::under_the_grass(park, part);
        bool deep = false, any = false;
        for (const auto &piece : skatepark::pieces(part)) {
            const float foot = part.base + piece.bottom;
            for (int i = 0; i <= steps; ++i)
                for (int j = 0; j <= steps; ++j) {
                    const float u = static_cast<float>(i) / steps, v = static_cast<float>(j) / steps;
                    const Vec2 local{kinetra::lerp(piece.box.min, piece.box.max, u).x,
                                     kinetra::lerp(piece.box.min, piece.box.max, v).y};
                    const float height = grass.height(skatepark::in_park(part, local));
                    any = any || height > foot;
                    const bool inside =
                        local.x > piece.box.min.x + near_edge && local.x < piece.box.max.x - near_edge &&
                        local.y > piece.box.min.y + near_edge && local.y < piece.box.max.y - near_edge;
                    deep = deep || (inside && height > foot + clear + 0.1f);
                }
        }
        CAPTURE(round);
        CAPTURE(part.place.x);
        CAPTURE(part.place.y);
        CAPTURE(int(part.kind));
        if (deep)
            CHECK(told);
        if (told)
            CHECK(any);
        ++(told ? under : free);
    }
    CHECK(under > 100);
    CHECK(free > 100);
}
