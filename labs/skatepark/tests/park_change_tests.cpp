#include "build_helpers.h"
#include "ride_helpers.h"

#include "skatepark/offers.h"
#include "skatepark/park_change.h"
#include "skatepark/surroundings.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <utility>
#include <vector>

using kinetra::Vec2;
using skatepark::Park;
using skatepark::PartKind;
using skatepark::Size;
using skatepark::testing::offered;

namespace {

skatepark::Part block(Vec2 place, float side = 4, float height = 1) {
    return {.kind = PartKind::platform,
            .place = place,
            .sizes = {{Size::length, side}, {Size::width, side}, {Size::height, height}}};
}

bool same_solids(const skatepark::ParkScene &one, const skatepark::ParkScene &other) {
    if (one.scene.size() != other.scene.size() || one.parts.size() != other.parts.size() ||
        one.land.size() != other.land.size() || one.around.size() != other.around.size())
        return false;
    const auto same = [&](const auto &mine, const auto &theirs) {
        return std::ranges::equal(mine, theirs, [&](auto a, auto b) {
            return kinetra::bounds(one.scene.solid(a)) == kinetra::bounds(other.scene.solid(b)) &&
                   one.scene.solid(a).pose() == other.scene.solid(b).pose() &&
                   one.scene.solid(a).shape().index() == other.scene.solid(b).shape().index();
        });
    };
    for (std::size_t part = 0; part < one.parts.size(); ++part)
        if (!same(one.parts[part], other.parts[part]))
            return false;
    return same(one.land, other.land) && same(one.around, other.around);
}

std::vector<kinetra::Vec3> ride_through(const skatepark::ParkScene &place, const skatepark::Spot &start) {
    skatepark::Rider rider(place.scene, start);
    std::vector<kinetra::Vec3> line;
    for (int tick = 0; tick < 360; ++tick) {
        rider.step(place.scene, {.direction = {tick > 200 ? 0.4f : 0.f, 1}, .pop = tick % 90 > 60});
        line.push_back(rider.state().board.position);
    }
    return line;
}

}

TEST_CASE("Every part on offer can stand in every turn, on the grid, and be built") {
    std::vector<PartKind> kinds;
    for (const auto &offer : skatepark::parts_on_offer()) {
        CAPTURE(skatepark::name(offer.kind));
        CHECK(std::ranges::find(kinds, offer.kind) == kinds.end());
        kinds.push_back(offer.kind);
        const float drop = offer.sizes[Size::drop];
        for (int turn = 0; turn < skatepark::turns; ++turn) {
            auto part = offer;
            part.turn = turn;
            part.base = drop;
            CHECK_FALSE(skatepark::size_problem(part));
            CHECK_FALSE(skatepark::build_problem(part));
            const auto floor =
                part.kind == PartKind::ground ? Park{} : Park{skatepark::testing::wide_ground()};
            if (drop == 0)
                CHECK(skatepark::Builder(floor).try_place(part).allowed());
        }
    }
    CHECK(kinds.size() == static_cast<std::size_t>(PartKind::count) - 1);
}

TEST_CASE("Ramps, stairs and their rails on offer fit against the platform on offer") {
    skatepark::Builder builder({skatepark::testing::wide_ground()});
    REQUIRE(builder.place(offered(PartKind::platform)).allowed());
    for (const auto kind : {PartKind::bank, PartKind::stairs}) {
        CAPTURE(skatepark::name(kind));
        auto ramp = offered(kind);
        ramp.place = {3, 0};
        const auto stands = builder.place(ramp);
        REQUIRE(stands.allowed());
        CHECK(stands.parts.front().base == 0);
        for (const auto &[slider, x] : {std::pair{PartKind::down_rail, 3.f}, {PartKind::down_ledge, 2.f}}) {
            CAPTURE(skatepark::name(slider));
            auto along = offered(slider);
            along.place = {x, 0};
            const auto attempt = builder.try_place(along);
            CAPTURE(attempt.refusal);
            CHECK(attempt.allowed());
        }
        builder.undo();
    }
}

TEST_CASE("A scene changed part by part is the scene of the whole park, and rides the same") {
    for (const unsigned seed : {1u, 2u, 3u}) {
        CAPTURE(seed);
        std::mt19937 random{seed};
        skatepark::Builder builder({skatepark::testing::wide_ground()});
        Park park = builder.park();
        auto place = skatepark::park_scene(park);
        for (int step = 0; step < 60; ++step) {
            if (step % 7 == 6)
                builder.undo();
            else
                skatepark::testing::random_step(builder, random);
            const auto change = skatepark::park_change(park, builder.park());
            skatepark::change_scene(place, builder.park(), change);
            park = builder.park();
            const auto whole = skatepark::park_scene(park);
            REQUIRE(same_solids(place, whole));
            if (step % 20 == 19)
                CHECK(ride_through(place, {.place = {-8, 0}}) == ride_through(whole, {.place = {-8, 0}}));
        }
    }
}

TEST_CASE("One change keeps every other part as it was built") {
    skatepark::Builder builder(skatepark::reference_park());
    const auto before = builder.park();
    const auto fresh = [&] {
        const auto change = skatepark::park_change(before, builder.park());
        return std::ranges::count_if(change.kept, [](const auto &from) { return !from.has_value(); });
    };
    auto pad = block({4, -25}, 2, 0.25f);
    REQUIRE(builder.place(pad).allowed());
    CHECK(fresh() == 1);
    builder.undo();
    CHECK(fresh() == 0);
    const auto gone = builder.remove(5);
    CHECK(gone > 1);
    CHECK(fresh() == 0);
    CHECK(skatepark::park_change(before, builder.park()).kept.size() == before.size() - gone);
}

TEST_CASE("The land follows the edge of a park without grass, and the grass that is there") {
    const Park small{skatepark::testing::ground(20, 20)};
    auto inside = small, outside = small, grass = small;
    inside.push_back(block({0, 0}));
    outside.push_back(block({20, 0}));
    grass.push_back(skatepark::reference_park().front());
    CHECK_FALSE(skatepark::park_change(small, inside).land);
    CHECK(skatepark::park_change(small, outside).land);
    CHECK(skatepark::park_change(small, grass).land);
    CHECK_FALSE(skatepark::park_change(grass, grass).land);
}

TEST_CASE("The trees and houses follow the edge of the park, with and without grass") {
    auto wide = skatepark::testing::ground(6, 6);
    for (const auto &[park, aside] : {std::pair{Park{skatepark::testing::ground(30, 30)}, Vec2{18, 0}},
                                      {skatepark::reference_park(), Vec2{52.4f, -18.5f}}}) {
        CAPTURE(park.size());
        auto wider = park, within = park;
        wide.place = aside;
        wider.push_back(wide);
        within.push_back(block({0, 0}));
        CHECK_FALSE(skatepark::park_change(park, within).around);
        const auto change = skatepark::park_change(park, wider);
        CHECK(change.around);
        auto place = skatepark::park_scene(park);
        const auto before = skatepark::park_scene(park);
        CHECK(same_solids(place, before));
        skatepark::change_scene(place, wider, change);
        CHECK(same_solids(place, skatepark::park_scene(wider)));
        skatepark::change_scene(place, park, skatepark::park_change(wider, park));
        CHECK(same_solids(place, before));
    }
}

TEST_CASE("Nobody begins on the roof of a house") {
    auto far = skatepark::testing::ground(20, 20);
    far.place = {40, 0};
    const Park park{far};
    const auto place = skatepark::park_scene(park);
    const auto roof = skatepark::surroundings(park).houses.front().pose.position;
    const auto start = skatepark::nearest_start(park, place, {.place = {roof.x, roof.y}});
    CHECK(skatepark::part_under(place, start.place) == 0u);
}

TEST_CASE("The start stays where it is while it is level there, and else goes to the nearest level part") {
    const skatepark::Spot wanted{.place = {5, 0}, .turn = 3};
    const auto start = [&](const Park &park) {
        return skatepark::nearest_start(park, skatepark::park_scene(park), wanted);
    };
    const auto ground = skatepark::testing::ground(20, 20);
    CHECK(start({ground}).place.x == 5);
    CHECK(start({ground, block({5, 0})}).place.x == 5);
    const skatepark::Part ledge{.kind = PartKind::ledge,
                                .place = {5, 0},
                                .sizes = {{Size::length, 3}, {Size::width, 0.5f}, {Size::height, 0.5f}}};
    const auto beside = start({ground, ledge});
    CHECK(kinetra::distance(beside.place, wanted.place) > 0.4f);
    CHECK(beside.turn == 3);
    auto far = ground;
    far.place = {40, 0};
    const auto moved = start({far});
    CHECK(moved.place.x == doctest::Approx(31));
    CHECK(moved.place.y == doctest::Approx(0));
    CHECK(start({}).place.x == 5);
    CHECK(start({skatepark::reference_park().front()}).place.x == 5);
}

TEST_CASE("Whoever is left alone rides on, and whoever gets a part over them begins at the start") {
    const skatepark::Spot start{.place = {-8, 0}};
    const Park park{skatepark::testing::ground(30, 30)};
    skatepark::testing::Ride ride(park, start);
    ride.go(1, {.direction = {0, 1}});
    REQUIRE(ride.rider.speed() > 1);
    const auto before = ride.rider.state();
    const auto room = skatepark::room_around(park, ride.place, before);
    const auto changed = [&](const Park &after) {
        auto place = skatepark::park_scene(park);
        skatepark::change_scene(place, after, skatepark::park_change(park, after));
        return skatepark::ride_on(after, place, ride.rider, start, room).state();
    };
    auto away = park;
    away.push_back(block({0, 10}));
    const auto on = changed(away);
    CHECK(on.board == before.board);
    CHECK(on.ticks == before.ticks);
    CHECK_FALSE(on.proven);
    CHECK(on.safe.position.x == doctest::Approx(-8));

    for (const float height : {0.25f, 3.f}) {
        CAPTURE(height);
        auto over = park;
        over.push_back(block({before.board.position.x, before.board.position.y}, 4, height));
        const auto anew = changed(over);
        CHECK(anew.board.pose().position.x == doctest::Approx(-8));
        CHECK(anew.ticks == before.ticks);
        CHECK(kinetra::length(anew.board.velocity) == 0);
    }
    CHECK(changed({}).board.pose().position.x == doctest::Approx(-8));
    constexpr float between_posts = 0.5f;
    for (const auto kind : {PartKind::square_rail, PartKind::round_rail})
        for (int turn = 0; turn < skatepark::turns; ++turn) {
            CAPTURE(int(kind));
            CAPTURE(turn);
            auto over = park;
            over.push_back(offered(kind));
            over.back().place = Vec2{before.board.position.x, before.board.position.y} +
                                skatepark::heading(turn) * between_posts;
            over.back().turn = turn;
            CHECK(changed(over).board.pose().position.x == doctest::Approx(-8));
        }
}

TEST_CASE("A rider on the grass begins at the start when a tree arrives beside them, and else rides on") {
    const auto start = skatepark::reference_start();
    const auto park = skatepark::reference_park();
    auto wider = park;
    wider.push_back(skatepark::testing::ground(6, 6));
    wider.back().place = {52.4f, -18.5f};
    const auto change = skatepark::park_change(park, wider);
    REQUIRE(change.around);
    REQUIRE_FALSE(change.land);
    const auto old = skatepark::surroundings(park).trees, now = skatepark::surroundings(wider).trees;
    auto after = skatepark::park_scene(park);
    skatepark::change_scene(after, wider, change);
    skatepark::testing::Ride ride(park, start);
    const auto changed = [&](Vec2 at, Vec2 heading) {
        const auto grass = ride.place.scene.cast({kinetra::at_height(at, 50), {0, 0, -1}}, 100);
        REQUIRE(grass);
        skatepark::testing::fly_at(ride, grass->point() + kinetra::Vec3{0, 0, 0.05f}, heading, 0);
        ride.go(0.5f);
        REQUIRE(ride.rider.state().stance == skatepark::Stance::riding);
        const auto before = ride.rider.state();
        const auto room = skatepark::room_around(park, ride.place, before);
        const auto next = skatepark::ride_on(wider, after, ride.rider, start, room).state();
        return std::pair{before.board, next.board};
    };
    constexpr float beside = 0.7f, clear = 3;
    int arrived = 0;
    for (const auto &tree : now) {
        const Vec2 foot{tree.foot.x, tree.foot.y};
        const auto away = [&](const skatepark::Tree &other) {
            return &other == &tree || kinetra::distance({other.foot.x, other.foot.y}, foot) > 2 * clear;
        };
        if (tree.ring != 0 || !std::ranges::all_of(old, away) || !std::ranges::all_of(now, away))
            continue;
        ++arrived;
        CAPTURE(foot.x);
        CAPTURE(foot.y);
        const auto near = changed(foot + Vec2{beside, 0}, {-1, 0}).second;
        CHECK(near.position.x == doctest::Approx(start.place.x));
        CHECK(near.position.y == doctest::Approx(start.place.y));
        const auto [before, on] = changed(foot + Vec2{clear, 0}, {-1, 0});
        CHECK(on == before);
    }
    CHECK(arrived > 5);
}

TEST_CASE(
    "A rider beside a tree that stays rides on when a part arrives elsewhere, on every side of the tree") {
    const auto start = skatepark::reference_start();
    const auto park = skatepark::reference_park();
    auto fuller = park;
    fuller.push_back(block({0, 0}));
    const auto change = skatepark::park_change(park, fuller);
    REQUIRE_FALSE(change.around);
    auto after = skatepark::park_scene(park);
    skatepark::change_scene(after, fuller, change);
    skatepark::testing::Ride ride(park, start);
    constexpr float beside = 0.7f, a_metre = 1;
    int stayed = 0;
    for (const auto &tree : skatepark::surroundings(park).trees) {
        if (tree.ring != 0)
            continue;
        for (int turn = 0; turn < skatepark::turns; ++turn) {
            const auto out = skatepark::heading(turn);
            const Vec2 at = Vec2{tree.foot.x, tree.foot.y} + out * beside;
            CAPTURE(at.x);
            CAPTURE(at.y);
            const auto grass = ride.place.scene.cast({kinetra::at_height(at, 50), {0, 0, -1}}, 100);
            REQUIRE(grass);
            skatepark::testing::fly_at(ride, grass->point() + kinetra::Vec3{0, 0, 0.05f}, out, 0);
            ride.go(0.5f);
            const auto before = ride.rider.state();
            REQUIRE(before.stance == skatepark::Stance::riding);
            const auto room = skatepark::room_around(park, ride.place, before);
            REQUIRE(room.at_head < a_metre);
            const auto next = skatepark::ride_on(fuller, after, ride.rider, start, room).state();
            CHECK(next.board == before.board);
            CHECK(next.ticks == before.ticks);
            ++stayed;
        }
    }
    CHECK(stayed > 0);
}

TEST_CASE("A park that is the same again carries the ride on, rolling and in a grind") {
    const skatepark::Spot start{.place = {-8, 0}};
    constexpr float rail_height = 0.4f;
    Park park{skatepark::testing::ground(30, 30)};
    park.push_back({.kind = PartKind::round_rail,
                    .sizes = {{Size::length, 6}, {Size::width, 0.06f}, {Size::height, rail_height}}});
    for (const bool grind : {false, true}) {
        CAPTURE(grind);
        skatepark::testing::Ride ride(park, start), other(park, start);
        for (auto *each : {&ride, &other}) {
            if (!grind) {
                each->go(1, {.direction = {0, 1}});
                continue;
            }
            auto state = each->rider.state();
            state.board = kinetra::rolling_state_at({{-2.5f, 0, rail_height + 0.05f}, {}},
                                                    {0, 0, skatepark::feel::stand});
            state.board.velocity = {3, 0, 0};
            each->rider.state(state);
            for (int i = 0; i < 60 && !each->rider.grinding(); ++i)
                each->go(skatepark::feel::tick_seconds);
            each->go(0.1f);
        }
        const auto before = ride.rider.state();
        REQUIRE(before.board.sliding() == grind);
        const auto room = skatepark::room_around(park, ride.place, before);
        skatepark::change_scene(ride.place, {}, skatepark::park_change(park, {}));
        skatepark::change_scene(ride.place, park, skatepark::park_change({}, park));
        ride.rider = skatepark::ride_on(park, ride.place, ride.rider, start, room);
        const auto after = ride.rider.state().board;
        CHECK(after.position == before.board.position);
        CHECK(after.velocity == before.board.velocity);
        CHECK(after.sliding() == grind);
        for (const auto &wheel : after.wheels)
            CHECK((!wheel || ride.place.scene.contains(wheel->solid)));
        for (int i = 0; i < 120; ++i) {
            for (auto *each : {&ride, &other})
                each->go(skatepark::feel::tick_seconds);
            REQUIRE(kinetra::length(ride.rider.state().board.position - other.rider.state().board.position) <
                    1e-4f);
            REQUIRE(ride.rider.grinding() == other.rider.grinding());
        }
    }
}

TEST_CASE("A rider who lies on the ground gets up at the start of a changed park") {
    const skatepark::Spot start{.place = {-8, 0}};
    const Park park{skatepark::testing::ground(30, 30)};
    skatepark::testing::Ride ride(park, start);
    ride.go(1, {.direction = {0, 1}});
    auto lying = ride.rider.state();
    lying.stance = skatepark::Stance::fallen;
    ride.rider.state(lying);
    const auto room = skatepark::room_around(park, ride.place, lying);
    const auto anew = skatepark::ride_on(park, ride.place, ride.rider, start, room).state();
    CHECK(anew.stance == skatepark::Stance::riding);
    CHECK(anew.board.position.x == doctest::Approx(-8));
}

TEST_CASE("The start gives way to a part on it or close beside it, and goes no further than it must") {
    const auto ground = skatepark::testing::ground(40, 40);
    const auto start = [&](skatepark::Part part, Vec2 at, Vec2 flag) {
        part.place = at;
        const Park park{ground, part};
        const auto place = skatepark::park_scene(park);
        const auto found = skatepark::nearest_start(park, place, {.place = flag}).place;
        const auto under = skatepark::part_under(place, found);
        CHECK(under == 0u);
        return kinetra::distance(found, flag);
    };
    for (const Vec2 flag : {Vec2{-9, 0}, Vec2{0, 0}, Vec2{6, -7}}) {
        CAPTURE(flag.x);
        for (const auto kind : {PartKind::kicker, PartKind::ledge, PartKind::round_rail}) {
            CAPTURE(int(kind));
            const float gone = start(offered(kind), flag, flag);
            CHECK(gone > 0.4f);
            CHECK(gone < 2.5f);
        }
    }
    CHECK(start(offered(PartKind::round_rail), {4.4f, 3.1f}, {4.4f, 3}) > 0.3f);
    CHECK(start(offered(PartKind::round_rail), {4.4f, 4}, {4.4f, 3}) == 0);
}

TEST_CASE("A start with a new part on it or against it goes to level floor beside that part") {
    const auto ground = skatepark::testing::ground(40, 40);
    int placed = 0;
    for (const Vec2 at : {Vec2{0, 0}, Vec2{-9, 0}, Vec2{12, 7}, Vec2{4.4f, 3}})
        for (const auto &offer : skatepark::parts_on_offer())
            for (int turn = 0; turn < skatepark::turns; ++turn) {
                auto part = offer;
                part.place = at;
                part.turn = turn;
                skatepark::Builder builder({ground});
                if (!builder.place(part).allowed())
                    continue;
                ++placed;
                CAPTURE(at.x);
                CAPTURE(int(part.kind));
                CAPTURE(turn);
                const auto &park = builder.park();
                const auto place = skatepark::park_scene(park);
                const auto start = skatepark::nearest_start(park, place, {.place = at}).place;
                const auto height = [&](Vec2 aside) {
                    const auto hit =
                        place.scene.cast({kinetra::at_height(start + aside, 50), {0, 0, -1}}, 100);
                    REQUIRE(hit.has_value());
                    return hit->point().z;
                };
                constexpr float half_board = 0.3f, half_track = 0.1f;
                constexpr int samples = 20;
                float unevenness = 0;
                for (int along = -samples; along <= samples; ++along)
                    for (const float across : {-half_track, 0.f, half_track})
                        unevenness = std::max(
                            unevenness,
                            std::abs(height({half_board * static_cast<float>(along) / samples, across}) -
                                     height({})));
                CHECK(unevenness < 0.02f);
                const auto box = skatepark::extent(park.back());
                const float reach = kinetra::distance(box.min, box.max) / 2;
                CHECK(kinetra::distance(start, at) <= reach + 1.5f);
            }
    CHECK(placed > 350);
}

TEST_CASE("No part on offer can be put over a rider who then rides on inside it") {
    const skatepark::Spot start{.place = {-8, 0}};
    const Park park{skatepark::testing::ground(40, 40)};
    skatepark::testing::Ride ride(park, start);
    ride.go(1, {.direction = {0, 1}});
    const auto before = ride.rider.state();
    REQUIRE(before.board.position.x > -7);
    const auto room = skatepark::room_around(park, ride.place, before);
    int placed = 0;
    for (const auto &offer : skatepark::parts_on_offer())
        for (int turn = 0; turn < skatepark::turns; ++turn) {
            auto part = offer;
            part.place = {before.board.position.x, before.board.position.y};
            part.turn = turn;
            skatepark::Builder builder(park);
            if (!builder.place(part).allowed())
                continue;
            ++placed;
            CAPTURE(int(part.kind));
            CAPTURE(turn);
            auto place = skatepark::park_scene(park);
            skatepark::change_scene(place, builder.park(), skatepark::park_change(park, builder.park()));
            const auto after = skatepark::ride_on(builder.park(), place, ride.rider, start, room).state();
            CHECK(after.board.pose().position.x == doctest::Approx(-8));
        }
    CHECK(placed > 60);
}
