#include "skatepark/presentation/session.h"
#include "skatepark/presentation/top_view.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>

using kinetra::Key;
using kinetra::Runtime;
using kinetra::SyntheticInput;

namespace {

using Pixel = std::array<std::uint8_t, 4>;

Pixel seen_at(Runtime &runtime, kinetra::Vec2 place) {
    const auto at = runtime.camera.world_to_screen(place);
    return runtime.reader().frame().pixel(static_cast<int>(at.x), static_cast<int>(at.y));
}

int brightness(const Pixel &pixel) {
    return pixel[0] + pixel[1] + pixel[2];
}

}

TEST_CASE("The park is seen from above, whole, with each surface in its place") {
    Runtime runtime("Skatepark", 1280, 800);
    const auto park = skatepark::reference_park();
    const auto session = skatepark::create_session(park);
    runtime.reader().read_back(true);
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    const auto extent = skatepark::park_extent(park);
    for (const auto corner : {extent.min, extent.max}) {
        const auto at = runtime.camera.world_to_screen(corner);
        CHECK(at.x > 0);
        CHECK(at.x < 1280);
        CHECK(at.y > 0);
        CHECK(at.y < 800);
    }
    session->render(runtime);
    const auto asphalt = seen_at(runtime, {2, -38}), grass = seen_at(runtime, {14, -30}),
               sand = seen_at(runtime, {-16, -35}), bowl = seen_at(runtime, {0, 1.8f}),
               deck = seen_at(runtime, {0, 6});
    CHECK(grass[1] > grass[0]);
    CHECK(grass[1] > grass[2]);
    CHECK(sand[0] > sand[2] + 30);
    CHECK(brightness(asphalt) < brightness(bowl));
    CHECK(brightness(bowl) < brightness(deck));
    CHECK(brightness(seen_at(runtime, {5.94f, -21.6f})) > brightness(asphalt) + 100);
}

TEST_CASE("Every kind of part draws in every turn") {
    Runtime runtime("Skatepark turned", 640, 480);
    for (int turn = 0; turn < skatepark::turns; ++turn) {
        auto park = skatepark::reference_park();
        for (auto &part : park)
            part.turn = turn;
        const auto session = skatepark::create_session(park);
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        CHECK_NOTHROW(session->render(runtime));
    }
}

TEST_CASE("The wheel zooms between the whole park and close by, and the keys stay over the park") {
    Runtime runtime("Skatepark zoom", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park());
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    const float whole = runtime.camera.pixels_per_unit;
    session->advance(0, input.scroll(5).next_frame(), runtime.camera);
    CHECK(runtime.camera.pixels_per_unit > whole);
    session->advance(0, input.scroll(-50).next_frame(), runtime.camera);
    CHECK(runtime.camera.pixels_per_unit == doctest::Approx(whole));
    const float start = runtime.camera.position.x;
    input.press(Key::d);
    for (int frame = 0; frame < 100; ++frame)
        session->advance(0.1, input.next_frame(), runtime.camera);
    CHECK(runtime.camera.position.x > start);
    CHECK(runtime.camera.position.x <= skatepark::park_extent(skatepark::reference_park()).max.x);
}

TEST_CASE("The basin of a turned bowl is drawn where the part places it") {
    Runtime runtime("Skatepark basin", 640, 480);
    runtime.reader().read_back(true);
    skatepark::Part bowl{.kind = skatepark::PartKind::bowl,
                         .place = {5, -2},
                         .sizes = {{skatepark::Size::length, 14},
                                   {skatepark::Size::width, 10},
                                   {skatepark::Size::height, 2},
                                   {skatepark::Size::radius, 1},
                                   {skatepark::Size::basin_length, 8},
                                   {skatepark::Size::basin_width, 1},
                                   {skatepark::Size::basin_offset, 3}}};
    for (int turn = 0; turn < skatepark::turns; ++turn) {
        CAPTURE(turn);
        bowl.turn = turn;
        REQUIRE(skatepark::park_problems({bowl}).empty());
        const auto session = skatepark::create_session({bowl});
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto light_at = [&](kinetra::Vec2 local) {
            return brightness(seen_at(runtime, skatepark::in_park(bowl, local)));
        };
        const int deck = light_at({0, -3});
        for (const float along : {-3.5f, 0.f, 3.5f})
            CHECK(light_at({along, 3}) < deck);
        CHECK(light_at({6, 3}) == deck);
        CHECK(light_at({0, 0}) == deck);
    }
}

TEST_CASE("What stands on a platform is seen on it, whatever the order of the parts") {
    Runtime runtime("Skatepark order", 640, 480);
    runtime.reader().read_back(true);
    const skatepark::Part platform{
        .kind = skatepark::PartKind::platform,
        .sizes = {{skatepark::Size::length, 6}, {skatepark::Size::width, 6}, {skatepark::Size::height, 1}}};
    const skatepark::Part pad{.kind = skatepark::PartKind::pad,
                              .surface = skatepark::Surface::wood,
                              .base = 1,
                              .sizes = {{skatepark::Size::length, 2},
                                        {skatepark::Size::width, 2},
                                        {skatepark::Size::height, 0.25f}}};
    for (const auto &park : {skatepark::Park{platform, pad}, skatepark::Park{pad, platform}}) {
        const auto session = skatepark::create_session(park);
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto wood = seen_at(runtime, {0, 0}), concrete = seen_at(runtime, {2, 0});
        CHECK(wood[0] > wood[2] + 50);
        CHECK(concrete[0] < concrete[2] + 50);
    }
}

TEST_CASE("A funbox is drawn only where one of its pieces takes a place") {
    Runtime runtime("Skatepark funbox", 640, 480);
    runtime.reader().read_back(true);
    const skatepark::Part funbox{.kind = skatepark::PartKind::funbox,
                                 .sizes = {{skatepark::Size::length, 3},
                                           {skatepark::Size::width, 6},
                                           {skatepark::Size::height, 1},
                                           {skatepark::Size::deck, 1},
                                           {skatepark::Size::deck_width, 2},
                                           {skatepark::Size::ledge_length, 4},
                                           {skatepark::Size::ledge_width, 0.5f},
                                           {skatepark::Size::ledge_height, 1},
                                           {skatepark::Size::bench_length, 2},
                                           {skatepark::Size::bench_width, 1},
                                           {skatepark::Size::bench_height, 0.5f}}};
    auto without_bench = funbox;
    without_bench.sizes[skatepark::Size::bench_height] = 0;
    for (const auto &part : {funbox, without_bench}) {
        const auto session = skatepark::create_session({part});
        SyntheticInput input;
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto free = seen_at(runtime, {-1.75f, 2});
        CHECK(seen_at(runtime, {-1, 1}) != free);
        CHECK(seen_at(runtime, {1.5f, 0}) != free);
        CHECK((seen_at(runtime, {-1.75f, 0.5f}) != free) == (skatepark::pieces(part).size() == 3));
    }
}
