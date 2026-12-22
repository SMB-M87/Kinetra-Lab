#include "skatepark/park.h"

#include <doctest/doctest.h>

#include <algorithm>

using namespace skatepark;

namespace {

Part platform(kinetra::Vec2 place, float base = 0) {
    return {.kind = PartKind::platform,
            .place = place,
            .base = base,
            .sizes = {{Size::length, 6}, {Size::width, 6}, {Size::height, 1}}};
}
Part ledge(kinetra::Vec2 place, float base = 0) {
    return {.kind = PartKind::ledge,
            .place = place,
            .base = base,
            .sizes = {{Size::length, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}}};
}
Part bank(kinetra::Vec2 place) {
    return {.kind = PartKind::bank,
            .place = place,
            .sizes = {{Size::length, 2}, {Size::width, 4}, {Size::height, 1}}};
}
Part down_rail(kinetra::Vec2 place, float drop) {
    return {.kind = PartKind::down_rail,
            .surface = Surface::metal,
            .place = place,
            .base = 1,
            .sizes = {{Size::run, 2}, {Size::width, 0.05f}, {Size::height, 0.5f}, {Size::drop, drop}}};
}
Part funbox() {
    return {.kind = PartKind::funbox,
            .sizes = {{Size::length, 3},
                      {Size::width, 6},
                      {Size::height, 0.3f},
                      {Size::deck, 1},
                      {Size::deck_width, 2},
                      {Size::ledge_length, 4},
                      {Size::ledge_width, 0.5f},
                      {Size::ledge_height, 0.3f},
                      {Size::bench_length, 2},
                      {Size::bench_width, 1},
                      {Size::bench_height, 1}}};
}
Part ground() {
    return {.kind = PartKind::ground,
            .surface = Surface::asphalt,
            .sizes = {{Size::length, 40}, {Size::width, 40}}};
}

}

TEST_CASE("Parts may touch, stand on the ground and stand on a platform") {
    CHECK(park_problems({}).empty());
    CHECK(park_problems({ground(), platform({0, 0}), platform({6, 0}), ledge({0, 0}, 1)}).empty());
}

TEST_CASE("Two parts in the same place are refused, also when turned") {
    const auto problems = park_problems({platform({0, 0}), ledge({1, 1})});
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().part == 0);
    CHECK(problems.front().other == 1);
    CHECK(problems.front().text == "platform and ledge take the same place");
    CHECK(park_problems({ground(), ground()}).size() == 1);

    auto turned = ledge({3.6f, 0});
    CHECK(park_problems({platform({0, 0}), turned}).size() == 1);
    turned.turn = 2;
    CHECK(park_problems({platform({0, 0}), turned}).empty());
}

TEST_CASE("A raised part needs something at its height below it") {
    for (const auto &wrong : {ledge({0, 0}, 1.5f), ledge({20, 0}, 1)}) {
        const auto problems = park_problems({platform({0, 0}), wrong});
        REQUIRE(problems.size() == 1);
        CHECK(problems.front().part == 1);
        CHECK(problems.front().text == "ledge stands on nothing");
    }
}

TEST_CASE("A rail runs down a bank only when it drops as far as the bank") {
    CHECK(park_problems({bank({0, 0}), down_rail({0, 0}, 1)}).empty());
    CHECK_FALSE(park_problems({bank({0, 0}), down_rail({0, 0}, 0.5f)}).empty());
    CHECK(carries(bank({0, 0}), down_rail({0, 0}, 1)));
    CHECK_FALSE(carries(bank({0, 0}), ledge({0, 0}, 1)));
}

TEST_CASE("A part of the wrong size is named before the places are compared") {
    auto wrong = ledge({0, 0});
    wrong.sizes[Size::height] = 90;
    const auto problems = park_problems({platform({0, 0}), wrong});
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().part == 1);
    CHECK_FALSE(problems.front().other);
}

TEST_CASE("The extent of a park holds every part") {
    const auto whole = park_extent({platform({0, 0}), ledge({20, 5})});
    CHECK(whole.min.x == doctest::Approx(-3));
    CHECK(whole.max.x == doctest::Approx(21));
    CHECK(whole.max.y == doctest::Approx(5.25f));
    CHECK(park_extent({}).half_extents().x > 0);
}

TEST_CASE("What runs down takes the place it runs through, not only the place it starts at") {
    const Part down_ledge{
        .kind = PartKind::down_ledge,
        .place = {3, 0},
        .base = 1,
        .sizes = {
            {Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}};
    CHECK(park_problems({ground(), platform({0, 0}), down_ledge}).empty());
    const auto problems = park_problems({ground(), platform({0, 0}), down_ledge, ledge({4.5f, 0})});
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().part == 2);
    CHECK(problems.front().other == 3);
}

TEST_CASE("The flat part of a down ledge stands on its floor, and only its run takes the place below") {
    const Part down_ledge{
        .kind = PartKind::down_ledge,
        .place = {3, 0},
        .base = 1,
        .sizes = {
            {Size::length, 2}, {Size::run, 2}, {Size::width, 0.5f}, {Size::height, 0.5f}, {Size::drop, 1}}};
    for (int turn = 0; turn < turns; ++turn) {
        CAPTURE(turn);
        auto turned = down_ledge;
        turned.turn = turn;
        const auto below = [&](float along) {
            auto part = ledge(in_park(turned, {along, 0}));
            part.turn = turn;
            part.sizes[Size::length] = 0.5f;
            return park_problems({part, turned});
        };
        const auto flat = below(-1);
        REQUIRE(flat.size() == 1);
        CHECK(flat.front().text == "down ledge stands on nothing");
        CHECK(std::ranges::any_of(below(1), [](const ParkProblem &problem) {
            return problem.text == "ledge and down ledge take the same place";
        }));
    }
    auto inside = down_ledge;
    inside.place = {0, 0};
    const auto problems = park_problems({platform({0, 0}), inside});
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().text == "platform and down ledge take the same place");
}

TEST_CASE("A rail that runs up where the bank runs down does not run along it") {
    auto against = down_rail({0, 0}, 1);
    against.turn = turns / 2;
    CHECK_FALSE(park_problems({bank({0, 0}), against}).empty());
    auto turned_bank = bank({0, 0});
    turned_bank.turn = turns / 2;
    CHECK(park_problems({turned_bank, against}).empty());
}

TEST_CASE("The order of the parts does not change what is refused") {
    auto park = reference_park();
    std::ranges::reverse(park);
    CHECK(park_problems(park).empty());
    for (const auto &wrong : {Park{platform({0, 0}), ledge({1, 1})}, Park{ledge({1, 1}), platform({0, 0})}}) {
        const auto problems = park_problems(wrong);
        REQUIRE(problems.size() == 1);
        CHECK(problems.front().part == 0);
        CHECK(problems.front().other == 1);
    }
}

TEST_CASE("A part on a pad on a platform stands, and at the platform's height it is in the pad") {
    const Part pad{.kind = PartKind::pad,
                   .base = 1,
                   .sizes = {{Size::length, 3}, {Size::width, 3}, {Size::height, 0.25f}}};
    CHECK(park_problems({platform({0, 0}), pad, ledge({0, 0}, 1.25f)}).empty());
    const auto problems = park_problems({platform({0, 0}), pad, ledge({0, 0}, 1)});
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().part == 1);
    CHECK(problems.front().other == 2);
}

TEST_CASE("A part turned by 45 degrees takes the place of its own shape, not of a box around it") {
    auto across_the_corner = ledge({3.5f, 3.5f});
    across_the_corner.turn = 3;
    CHECK(park_problems({platform({0, 0}), across_the_corner}).empty());
    across_the_corner.place = {3.1f, 3.1f};
    CHECK(park_problems({platform({0, 0}), across_the_corner}).size() == 1);
}

TEST_CASE("The extent of a park follows the turn of its parts") {
    auto turned = ledge({10, 5});
    turned.turn = 2;
    const auto whole = park_extent({turned});
    CHECK(whole.min.x == doctest::Approx(9.75f));
    CHECK(whole.max.x == doctest::Approx(10.25f));
    CHECK(whole.min.y == doctest::Approx(4));
    CHECK(whole.max.y == doctest::Approx(6));
}

TEST_CASE("A part cannot run through a bench that is the highest piece of its funbox") {
    auto low = platform({-5.25f, 0});
    low.sizes[Size::height] = 0.5f;
    const Park beside{low, funbox()};
    CHECK(park_problems(beside).empty());
    auto through = beside;
    through.push_back(ledge({-2.25f, 0}, 0.5f));
    const auto problems = park_problems(through);
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().text == "funbox and ledge take the same place");
}

TEST_CASE("The ground beside the bench and the ledge of a funbox is free, and the pieces are not") {
    for (int turn = 0; turn < turns; ++turn) {
        CAPTURE(turn);
        auto box = funbox();
        box.turn = turn;
        const auto small_ledge_at = [&](kinetra::Vec2 local) {
            auto part = ledge(in_park(box, local));
            part.turn = turn;
            part.sizes[Size::length] = 0.6f;
            part.sizes[Size::width] = 0.4f;
            return park_problems({ground(), box, part});
        };
        for (const kinetra::Vec2 free : {kinetra::Vec2{-1.75f, 2}, {-1.75f, -2}, {-1.1f, 2.5f}})
            CHECK(small_ledge_at(free).empty());
        for (const kinetra::Vec2 taken : {kinetra::Vec2{-1.75f, 0.9f}, {-1.1f, 1.8f}, {1, 2.5f}})
            CHECK(small_ledge_at(taken).size() == 1);
    }
}

TEST_CASE("A raised funbox stands on what is under one of its pieces, not under its free ground") {
    auto raised = funbox();
    raised.base = 1;
    auto below = platform({0, 0});
    CHECK(park_problems({below, raised}).empty());
    below.sizes[Size::length] = 1;
    below.sizes[Size::width] = 1;
    below.place = {-1.75f, 2};
    const auto problems = park_problems({below, raised});
    REQUIRE(problems.size() == 1);
    CHECK(problems.front().text == "funbox stands on nothing");
    below.place = {-1.75f, 0};
    CHECK(park_problems({below, raised}).empty());
}

TEST_CASE("A down ledge from a pad on a platform may end exactly on the ground, whatever the rounding") {
    auto low = platform({0, 0});
    low.sizes[Size::height] = 0.1f;
    const Part pad{.kind = PartKind::pad,
                   .place = {2, 0},
                   .base = top(low),
                   .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.13f}}};
    const Part down_ledge{.kind = PartKind::down_ledge,
                          .place = {3, 0},
                          .base = top(pad),
                          .sizes = {{Size::length, 2},
                                    {Size::run, 2},
                                    {Size::width, 0.5f},
                                    {Size::height, 0.5f},
                                    {Size::drop, 0.23f}}};
    CHECK(down_ledge.base < 0.23f);
    CHECK(park_problems({ground(), low, pad, down_ledge}).empty());
}
