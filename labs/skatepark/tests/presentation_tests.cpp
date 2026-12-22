#include "ride_helpers.h"

#include "skatepark/presentation/session.h"
#include "skatepark/presentation/top_view.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

using kinetra::Key;
using kinetra::Runtime;
using kinetra::SyntheticInput;

namespace {

using Pixel = std::array<std::uint8_t, 4>;

Pixel seen_at(Runtime &runtime, kinetra::Vec2 place) {
    const auto at = runtime.camera.world_to_screen(place);
    return runtime.reader().frame().pixel(static_cast<int>(at.x), static_cast<int>(at.y));
}

constexpr skatepark::Spot aside{.place = {200, 200}};

void look_from_above(kinetra::Session &session, Runtime &runtime, SyntheticInput &input) {
    session.advance(0, input.tap(Key::c).next_frame(), runtime.camera);
}

int brightness(const Pixel &pixel) {
    return pixel[0] + pixel[1] + pixel[2];
}

}

TEST_CASE("The park is seen from above, whole, with each surface in its place") {
    Runtime runtime("Skatepark", 1280, 800);
    const auto park = skatepark::reference_park();
    const auto session = skatepark::create_session(park, aside);
    runtime.reader().read_back(true);
    SyntheticInput input;
    look_from_above(*session, runtime, input);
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
        const auto session = skatepark::create_session(park, aside);
        SyntheticInput input;
        look_from_above(*session, runtime, input);
        CHECK_NOTHROW(session->render(runtime));
    }
}

TEST_CASE("The camera follows the rider, the wheel zooms, and C shows the whole park and back") {
    Runtime runtime("Skatepark zoom", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto frame = [&](double elapsed) { session->advance(elapsed, input.next_frame(), runtime.camera); };
    const auto off_center = [&] {
        const auto at = session->rider().state().board.pose().position;
        return kinetra::length(kinetra::Vec2{at.x, at.y} - runtime.camera.position);
    };
    frame(0);
    const float usual = runtime.camera.pixels_per_unit;
    input.press(Key::w);
    for (int i = 0; i < 60; ++i)
        frame(1.0 / 60);
    CHECK(session->rider().speed() > 3);
    CHECK(off_center() < 0.1f);
    input.scroll(3);
    frame(0);
    CHECK(runtime.camera.pixels_per_unit > usual);
    input.scroll(-50);
    frame(0);
    input.tap(Key::c);
    const float furthest = runtime.camera.pixels_per_unit;
    frame(0);
    CHECK(runtime.camera.pixels_per_unit == doctest::Approx(furthest));
    CHECK(off_center() > 1);
    input.tap(Key::c);
    frame(0);
    CHECK(off_center() < 0.1f);
}

TEST_CASE("Keys ride, pause and restart, and the strip tells speed, height and state") {
    Runtime runtime("Skatepark ride", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto run = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    const auto shown = [&](std::string_view text) {
        for (const auto &row : session->status())
            for (const auto &item : row)
                if (item.value == text)
                    return true;
        return false;
    };
    run(0.2);
    CHECK(shown("Riding"));
    CHECK(shown("0 km/h"));
    const auto start = session->rider().state().board.position;
    input.press(Key::up);
    run(0.7);
    input.release(Key::up);
    CHECK_FALSE(shown("0 km/h"));
    input.tap(Key::space);
    run(0.5);
    CHECK(shown("In the air"));
    input.tap(Key::p);
    run(0.1);
    CHECK(session->paused());
    CHECK(shown("Paused"));
    const auto ticks = session->rider().state().ticks;
    run(0.5);
    CHECK(session->rider().state().ticks == ticks);
    input.tap(Key::r);
    run(0.1);
    input.tap(Key::p);
    run(0.1);
    CHECK(session->rider().state().ticks > ticks);
    CHECK(kinetra::length(session->rider().state().board.position - start) < 0.05f);
}

TEST_CASE("A tap between two ticks is not lost") {
    Runtime runtime("Skatepark tap", 640, 480);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    for (int i = 0; i < 10; ++i)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    input.tap(Key::space);
    for (int i = 0; i < 400; ++i)
        session->advance(1.0 / 960, input.next_frame(), runtime.camera);
    CHECK(session->rider().state().pops == 1);
}

TEST_CASE("Fingers ride: the stick left, POP right") {
    Runtime runtime("Skatepark touch", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    input.touch_tap(9, {640, 260});
    run(3);
    input.touch_down(1, {150, 650});
    run(2);
    input.touch_move(1, {150, 540});
    run(60);
    CHECK(session->rider().speed() > 3);
    CHECK_NOTHROW(session->render(runtime));
    input.touch_up(1);
    run(2);
    bool popped = false;
    for (float x = 1240; x > 700 && !popped; x -= 40)
        for (float y = 780; y > 500 && !popped; y -= 40) {
            input.touch_tap(2, {x, y});
            run(30);
            popped = session->rider().state().pops > 0;
        }
    CHECK(popped);
}

TEST_CASE("Two fingers ride and pop at once, and lifting both lets go of everything") {
    Runtime runtime("Skatepark two fingers", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    const auto &state = session->rider().state();
    input.touch_tap(9, {640, 260});
    run(3);
    input.touch_down(1, {150, 650});
    run(2);
    input.touch_move(1, {150, 540});
    run(40);
    const float speed = session->rider().speed();
    CHECK(speed > 3);
    input.touch_down(2, {1240, 740});
    run(20);
    CHECK(state.stance == skatepark::Stance::crouching);
    CHECK(session->rider().speed() > speed - 1);
    input.touch_up(2);
    run(10);
    CHECK(state.pops == 1);
    CHECK(session->rider().airborne());
    input.touch_up(1);
    run(90);
    const float rolling = session->rider().speed();
    run(60);
    CHECK(session->rider().speed() < rolling);
    CHECK(state.pops == 1);
}

TEST_CASE("The rider is drawn where the rider is, riding and fallen in another color") {
    Runtime runtime("Skatepark rider", 1280, 800);
    runtime.reader().read_back(true);
    const skatepark::Park park{skatepark::testing::ground(),
                               {.kind = skatepark::PartKind::platform,
                                .place = {6, 0},
                                .sizes = {{skatepark::Size::length, 2},
                                          {skatepark::Size::width, 10},
                                          {skatepark::Size::height, 2}}}};
    const auto session = skatepark::create_session(park, {});
    const auto &state = session->rider().state();
    SyntheticInput input;
    const auto marker = [&] {
        session->render(runtime);
        return seen_at(runtime, {state.board.position.x, state.board.position.y});
    };
    session->advance(0, input.next_frame(), runtime.camera);
    const auto riding = marker();
    CHECK(riding[0] > riding[2] + 100);
    input.press(Key::w);
    for (int i = 0; i < 300 && state.stance != skatepark::Stance::fallen; ++i)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    REQUIRE(state.stance == skatepark::Stance::fallen);
    const auto fallen = marker();
    CHECK(fallen[0] > fallen[2] + 100);
    CHECK(fallen[1] + 50 < riding[1]);
}

TEST_CASE("The other riders are seen where they ride, in a color of their own, and stand still in a pause") {
    Runtime runtime("Skatepark riders", 1280, 800);
    runtime.reader().read_back(true);
    const skatepark::Park park{skatepark::testing::ground(24, 24)};
    const auto alone = skatepark::create_session(park, aside);
    CHECK(alone->others().count() == 0);
    const auto session = skatepark::create_session(park, aside, 4);
    const auto &others = session->others();
    REQUIRE(others.count() == 4);
    SyntheticInput input;
    look_from_above(*session, runtime, input);
    for (int i = 0; i < 240; ++i)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    CHECK(others.ticks() == session->rider().state().ticks);
    session->render(runtime);
    const float pixel = runtime.camera.world_length(1);
    for (std::size_t i = 0; i < others.count(); ++i) {
        const auto at = others.rider(i).state().board.pose().position;
        int bluest = 0;
        for (int across = -3; across <= 3; ++across)
            for (int along = -3; along <= 3; ++along) {
                const auto offset =
                    kinetra::Vec2{static_cast<float>(across), static_cast<float>(along)} * pixel;
                const auto seen = seen_at(runtime, kinetra::Vec2{at.x, at.y} + offset);
                bluest = std::max(bluest, seen[2] - seen[0]);
            }
        CHECK(bluest > 100);
    }
    input.tap(Key::p);
    session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    const auto print = others.fingerprint();
    session->advance(0.5, input.next_frame(), runtime.camera);
    CHECK(others.fingerprint() == print);
}

TEST_CASE("The player's own ride does not change when others are in the park") {
    Runtime runtime("Skatepark company", 640, 480);
    const auto alone = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    const auto together =
        skatepark::create_session(skatepark::reference_park(), skatepark::reference_start(), 4);
    REQUIRE(together->others().count() == 4);
    for (auto *session : {alone.get(), together.get()}) {
        SyntheticInput input;
        input.press(Key::w).press(Key::d);
        for (int i = 0; i < 180; ++i) {
            if (i == 120)
                input.tap(Key::r);
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        }
    }
    CHECK(alone->rider().state().ticks > 0);
    CHECK(together->rider().state() == alone->rider().state());
}

TEST_CASE("A park without a floor has no others to draw, however many are asked for") {
    Runtime runtime("Skatepark nobody", 640, 480);
    const auto session = skatepark::create_session({}, {}, 8);
    CHECK(session->others().count() == 0);
    SyntheticInput input;
    session->advance(0.1, input.next_frame(), runtime.camera);
    CHECK_NOTHROW(session->render(runtime));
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
        const auto session = skatepark::create_session({bowl}, aside);
        SyntheticInput input;
        look_from_above(*session, runtime, input);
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
        const auto session = skatepark::create_session(park, aside);
        SyntheticInput input;
        look_from_above(*session, runtime, input);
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
        const auto session = skatepark::create_session({part}, aside);
        SyntheticInput input;
        look_from_above(*session, runtime, input);
        session->render(runtime);
        const auto free = seen_at(runtime, {-1.75f, 2});
        CHECK(seen_at(runtime, {-1, 1}) != free);
        CHECK(seen_at(runtime, {1.5f, 0}) != free);
        CHECK((seen_at(runtime, {-1.75f, 0.5f}) != free) == (skatepark::pieces(part).size() == 3));
    }
}
