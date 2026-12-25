#include "build_helpers.h"

#include "skatepark/grass.h"
#include "skatepark/offers.h"
#include "skatepark/pieces.h"

#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <random>
#include <string>
#include <vector>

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

Part hill(float edge = 1) {
    return {.kind = PartKind::terrain,
            .surface = skatepark::Surface::grass,
            .grid = {.across = {-15, 15}, .along = {-15, 15}, .heights = {0, edge, 0, edge}}};
}

Part floor_at(Vec2 place) {
    return {.kind = PartKind::ground,
            .surface = skatepark::Surface::asphalt,
            .place = place,
            .sizes = {{Size::length, 9}, {Size::width, 9}}};
}

constexpr Vec2 beside_the_hill{25, 0}, half_out{41, 0}, past_the_slope{50, 0};
const std::string buried = "ground lies under the grass of the terrain";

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

TEST_CASE("A floor that lies wholly under the grass of a hill beside it is a problem of the park") {
    const auto problems = skatepark::park_problems({hill(), floor_at(beside_the_hill)});
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].text == buried);
    CHECK(problems[0].part == 1);
    CHECK(problems[0].other == 0);
    const auto turned = [](Part part, int turn) {
        part.place = skatepark::in_park({.turn = turn}, part.place);
        part.turn = turn;
        return part;
    };
    for (int turn = 0; turn < skatepark::turns; ++turn) {
        CAPTURE(turn);
        const auto found =
            skatepark::park_problems({turned(floor_at(beside_the_hill), turn), turned(hill(), turn)});
        REQUIRE(found.size() == 1);
        CHECK(found[0].part == 0);
        CHECK(found[0].other == 1);
    }
    const auto on_the_hill = skatepark::park_problems({hill(), floor_at({5, 0}), floor_at(half_out)});
    REQUIRE(on_the_hill.size() == 1);
    CHECK(on_the_hill[0].part == 1);
}

TEST_CASE("A floor of which a piece shows beside the grass stays valid, as in the reference park") {
    const Grass grass({hill()});
    REQUIRE(grass.height({half_out.x - 4, 0}) > skatepark::touching);
    REQUIRE(grass.height({half_out.x + 4, 0}) < 0);
    CHECK(skatepark::under_the_grass({hill()}, floor_at(half_out)));
    CHECK(skatepark::park_problems({hill(), floor_at(half_out)}).empty());
    CHECK(skatepark::park_problems({hill(), floor_at(past_the_slope)}).empty());
    CHECK(skatepark::park_problems({hill(0), floor_at(beside_the_hill)}).empty());
    CHECK(skatepark::park_problems({floor_at(beside_the_hill)}).empty());
    const auto park = skatepark::reference_park();
    CHECK(std::ranges::any_of(park, [&](const Part &part) {
        return part.kind == PartKind::ground && skatepark::under_the_grass(park, part);
    }));
    CHECK(skatepark::park_problems(park).empty());
}

TEST_CASE("A floor in a hill shows through a hole in the grass above it, and not through one beside it") {
    constexpr float apart = 3, reach = 4.5f;
    constexpr int outermost = 5;
    Part holed{.kind = PartKind::terrain, .surface = skatepark::Surface::grass};
    for (int line = -outermost; line <= outermost; ++line)
        holed.grid.across.push_back(apart * static_cast<float>(line));
    holed.grid.along = holed.grid.across;
    const auto lines = holed.grid.across.size();
    for (const int turn : {0, 3}) {
        holed.turn = turn;
        auto floor = floor_at({0, 0});
        floor.turn = turn;
        for (std::size_t row = 0; row < lines; ++row)
            for (std::size_t column = 0; column < lines; ++column) {
                CAPTURE(turn);
                CAPTURE(row);
                CAPTURE(column);
                holed.grid.heights.assign(lines * lines, 1);
                holed.grid.heights[row * lines + column] = -0.5f;
                const bool above =
                    std::abs(holed.grid.across[column]) < reach && std::abs(holed.grid.along[row]) < reach;
                CHECK(skatepark::park_problems({holed, floor}).empty() == above);
            }
    }
}

TEST_CASE("Grass that only touches a floor does not hide it, and grass just above that does") {
    auto lawn = hill(skatepark::touching);
    lawn.grid.heights.assign(4, skatepark::touching);
    CHECK(skatepark::park_problems({lawn, floor_at({0, 0})}).empty());
    lawn.grid.heights.assign(4, 2 * skatepark::touching);
    const auto problems = skatepark::park_problems({lawn, floor_at({0, 0})});
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].text == buried);
}

TEST_CASE("Only the floors asked about are told as hidden, and new grass asks about every floor") {
    const skatepark::Park park{floor_at({25, 0}), hill(), floor_at(past_the_slope), floor_at({25, 9.5f}),
                               ledge({-60, 0})};
    using Parts = std::vector<std::size_t>;
    const auto told = [&](const Parts &changed) {
        Parts found;
        for (const auto &problem : skatepark::park_problems(park, changed)) {
            CHECK(problem.text == buried);
            CHECK(problem.other == 1);
            found.push_back(problem.part);
        }
        CHECK(found == skatepark::floors_hidden_by_the_grass(park, changed));
        return found;
    };
    CHECK(told({}) == Parts{});
    CHECK(told({2, 4}) == Parts{});
    CHECK(told({3}) == Parts{3});
    CHECK(told({3, 2, 0}) == Parts{0, 3});
    CHECK(told({1}) == Parts{0, 3});
    CHECK(told({4, 3, 1}) == Parts{0, 3});
}

TEST_CASE("A floor is hidden exactly when no ray down on it finds the grass below it") {
    constexpr int lines = 9, steps = 10;
    constexpr float apart = 4, rough = 0.3f, unsure = 0.15f;
    std::mt19937 random{1615};
    int hidden = 0, shown = 0;
    for (int hills = 0; hills < 8; ++hills) {
        Part rolling{
            .kind = PartKind::terrain,
            .surface = skatepark::Surface::grass,
            .place = {kinetra::uniform_between(random, -40, 40), kinetra::uniform_between(random, -40, 40)},
            .turn = hills};
        for (int line = 0; line < lines; ++line)
            rolling.grid.across.push_back(apart * static_cast<float>(line));
        rolling.grid.along = rolling.grid.across;
        for (int crossing = 0; crossing < lines * lines; ++crossing)
            rolling.grid.heights.push_back(kinetra::uniform_between(random, -rough / 3, rough));
        const Grass grass({rolling});
        for (int round = 0; round < 24; ++round) {
            CAPTURE(hills);
            CAPTURE(round);
            auto floor = floor_at(skatepark::in_park(rolling, {kinetra::uniform_between(random, -8, 40),
                                                               kinetra::uniform_between(random, -8, 40)}));
            floor.sizes[Size::length] = kinetra::uniform_between(random, 1, 5);
            floor.sizes[Size::width] = kinetra::uniform_between(random, 1, 5);
            floor.turn = kinetra::uniform_index(random, skatepark::turns);
            float lowest = 1;
            for (int i = 1; i < steps; ++i)
                for (int j = 1; j < steps; ++j) {
                    const Vec2 local{floor.sizes[Size::length] * (static_cast<float>(i) / steps - 0.5f),
                                     floor.sizes[Size::width] * (static_cast<float>(j) / steps - 0.5f)};
                    lowest = std::min(lowest, grass.height(skatepark::in_park(floor, local)));
                }
            const bool told = !skatepark::park_problems({rolling, floor}).empty();
            CAPTURE(lowest);
            if (lowest < skatepark::touching)
                CHECK_FALSE(told);
            if (lowest > unsure)
                CHECK(told);
            ++(told ? hidden : shown);
        }
    }
    CHECK(hidden > 30);
    CHECK(shown > 30);
}

TEST_CASE("A floor past the end of the land is not under its grass") {
    auto far_hill = hill();
    far_hill.grid.across = {-500, -470};
    CHECK(skatepark::park_problems({far_hill, floor_at({450, 0})}).empty());
    Builder builder({far_hill});
    CHECK(builder.place(floor_at({450, 0})).allowed());
}

TEST_CASE("No floor that was placed, moved or turned while building is hidden by the grass") {
    constexpr int steps = 40;
    std::size_t hidden = 0;
    for (unsigned seed = 1; seed <= 3; ++seed) {
        CAPTURE(seed);
        std::mt19937 random{seed};
        auto start = skatepark::reference_park();
        const auto first_new = start.size();
        if (seed == 3)
            start = {hill()};
        Builder builder(start);
        for (int step = 0; step < steps; ++step) {
            auto floor = skatepark::testing::offered(PartKind::ground);
            floor.place = {kinetra::uniform_between(random, -60, 60),
                           kinetra::uniform_between(random, -95, 60)};
            floor.turn = kinetra::uniform_index(random, skatepark::turns);
            const auto &park = builder.park();
            const auto last = park.size() - 1;
            const auto attempt = step % 3 == 0 || park[last].kind != PartKind::ground
                                     ? builder.place(floor)
                                     : builder.move(last, floor.place, floor.turn);
            if (attempt.allowed())
                continue;
            auto tried = builder.park();
            tried.push_back(attempt.parts.front());
            if (skatepark::floors_hidden_by_the_grass(tried, std::array{tried.size() - 1}).empty())
                continue;
            ++hidden;
            CHECK(skatepark::under_the_grass(tried, tried.back()));
        }
        CHECK(builder.park().size() > (seed == 3 ? 1 : first_new));
        CHECK(skatepark::park_problems(builder.park()).empty());
        while (builder.undo()) {
        }
        CHECK(builder.park() == start);
    }
    CHECK(hidden > 0);
}

TEST_CASE("The builder does not lay a floor under the grass of a hill beside it") {
    Builder builder({hill()});
    const auto refused = builder.place(floor_at(beside_the_hill));
    CHECK(refused.refusal == reason);
    CHECK_FALSE(refused.in_the_way);
    CHECK(builder.place(floor_at(half_out)).refusal == reason);
    REQUIRE(builder.place(floor_at(past_the_slope)).allowed());
    CHECK_FALSE(builder.move(1, beside_the_hill).allowed());
    CHECK_FALSE(builder.move(0, {20, 0}).allowed());
    CHECK(builder.park() == skatepark::Park{hill(), floor_at(past_the_slope)});
}

TEST_CASE("The builder gives a floor the same reason wherever the grass stands above it") {
    Builder builder({hill()});
    for (const Vec2 place : {Vec2{5, 0}, beside_the_hill, half_out}) {
        CAPTURE(place.x);
        CHECK(builder.place(floor_at(place)).refusal == reason);
    }
}

TEST_CASE("The builder gives the same reason when a move or a turn hides a floor wholly under the grass") {
    auto partly = floor_at({33, 0});
    partly.sizes = {{Size::length, 20}, {Size::width, 3}};
    const skatepark::Park park{hill(), partly};
    Builder builder(park);
    const auto moved = builder.move(1, {24, 0}), turned = builder.turn(1, skatepark::turns / 4);
    for (const auto &attempt : {moved, turned}) {
        REQUIRE(attempt.parts.size() == 1);
        const skatepark::Park tried{hill(), attempt.parts.front()};
        CHECK(skatepark::floors_hidden_by_the_grass(tried, std::array{std::size_t{1}}).size() == 1);
        CHECK(attempt.refusal == reason);
        CHECK_FALSE(attempt.in_the_way);
    }
    CHECK(builder.park() == park);
}

TEST_CASE("A floor in the grass that also takes another floor's place is refused for that place") {
    Builder builder({hill(), floor_at(half_out)});
    const Vec2 over_both{33, 0};
    REQUIRE(skatepark::park_problems({hill(), floor_at(over_both)}).size() == 1);
    const auto refused = builder.place(floor_at(over_both));
    CHECK(refused.refusal == "ground and ground take the same place");
    CHECK(refused.in_the_way == 1);
}

TEST_CASE("The builder does not move a hill until it hides a floor that was partly under its grass") {
    const skatepark::Park park{hill(), floor_at(half_out)};
    Builder builder(park);
    const auto refused = builder.move(0, {10, 0});
    CHECK(refused.refusal == buried);
    CHECK(refused.in_the_way == 1);
    CHECK(builder.park() == park);
    CHECK(builder.move(0, {-10, 0}).allowed());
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
