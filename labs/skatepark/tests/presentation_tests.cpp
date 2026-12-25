#include "ride_helpers.h"

#include "skatepark/look.h"
#include "skatepark/offers.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/murals.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/presentation/surroundings_model.h"
#include "skatepark/presentation/top_view.h"
#include "skatepark/surroundings.h"

#include <glad/glad.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using kinetra::Key;
using kinetra::Runtime;
using kinetra::SyntheticInput;

namespace {

using Pixel = std::array<std::uint8_t, 4>;

Pixel seen_at(Runtime &runtime, kinetra::Vec2 place) {
    const auto at = runtime.camera.world_to_screen(place);
    return runtime.reader().frame().pixel(static_cast<int>(at.x), static_cast<int>(at.y));
}

skatepark::Spot beside(const skatepark::Park &park) {
    const auto extent = skatepark::park_extent(park);
    return {.place = {extent.max.x + 1, extent.center().y}};
}

void look_from_above(kinetra::Session &session, Runtime &runtime, SyntheticInput &input) {
    session.advance(0, input.tap(Key::c).next_frame(), runtime.camera);
}

int brightness(const Pixel &pixel) {
    return pixel[0] + pixel[1] + pixel[2];
}

constexpr skatepark::Spot on_the_bank{.place = {-10, 0}};

skatepark::Park bank_down_to_a_wall() {
    using skatepark::Size;
    return {skatepark::testing::ground(),
            {.kind = skatepark::PartKind::bank,
             .place = {-8, 0},
             .sizes = {{Size::length, 4}, {Size::width, 10}, {Size::height, 2}, {Size::deck, 2}}},
            {.kind = skatepark::PartKind::platform,
             .sizes = {{Size::length, 2}, {Size::width, 10}, {Size::height, 2}}}};
}

}

TEST_CASE("The park is seen from above, whole, with each surface in its place") {
    Runtime runtime("Skatepark", 1280, 800);
    const auto park = skatepark::reference_park();
    const auto session = skatepark::create_session(park, beside(park));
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
        const auto session = skatepark::create_session(park, beside(park));
        SyntheticInput input;
        look_from_above(*session, runtime, input);
        CHECK_NOTHROW(session->render(runtime));
    }
}

TEST_CASE("The map opens whole, the wheel zooms it toward the rider, and C leads back behind the board") {
    Runtime runtime("Skatepark map", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto frame = [&](double elapsed) { session->advance(elapsed, input.next_frame(), runtime.camera); };
    const auto off_center = [&] {
        const auto at = session->rider().state().board.pose().position;
        return kinetra::length(kinetra::Vec2{at.x, at.y} - runtime.camera.position);
    };
    input.tap(Key::c);
    frame(0);
    CHECK(session->view() == skatepark::RideView::map);
    const float whole = runtime.camera.pixels_per_unit;
    CHECK(off_center() > 1);
    input.scroll(3);
    frame(0);
    CHECK(runtime.camera.pixels_per_unit > whole);
    input.press(Key::w);
    for (int i = 0; i < 60; ++i)
        frame(1.0 / 60);
    CHECK(session->rider().speed() > 3);
    CHECK(off_center() < 0.1f);
    input.scroll(-50);
    frame(0);
    CHECK(runtime.camera.pixels_per_unit == doctest::Approx(whole));
    CHECK(off_center() > 1);
    input.tap(Key::c);
    frame(0);
    CHECK(session->view() == skatepark::RideView::behind);
}

TEST_CASE("Behind the board, sky, grass, asphalt and the board are drawn where the camera places them") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 800}, kinetra::Vec2{390, 844}}) {
        CAPTURE(size.x);
        Runtime runtime("Skatepark behind", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        const skatepark::Part ground{.kind = skatepark::PartKind::ground,
                                     .surface = skatepark::Surface::asphalt,
                                     .sizes = {{skatepark::Size::length, 30}, {skatepark::Size::width, 30}}};
        const auto session = skatepark::create_session({ground}, {.place = {-9, 0}});
        SyntheticInput input;
        input.press(Key::w);
        for (int i = 0; i < 60; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
        const kinetra::EyeCamera eye{session->eye(), runtime.camera.viewport};
        const auto drawn = [&](kinetra::Vec3 place) {
            const auto at = eye.screen(place);
            REQUIRE(at);
            return runtime.reader().frame().pixel(static_cast<int>(at->x), static_cast<int>(at->y));
        };
        const auto board = session->rider().state().board.pose();
        const auto on_deck = drawn(board.position + kinetra::Vec3{0, 0, 0.0635f});
        const auto beside = drawn({board.position.x, board.position.y + 1.2f, 0});
        CHECK(brightness(on_deck) + 40 < brightness(beside));
        CHECK(std::abs(beside[0] - beside[2]) < 30);
        const auto grass = drawn({board.position.x + 60, 0, 0});
        CHECK(grass[1] > grass[0] + 15);
        CHECK(grass[1] > grass[2] + 15);
        const auto sky =
            runtime.reader().frame().pixel(static_cast<int>(size.x / 2), static_cast<int>(size.y / 20));
        CHECK(sky[2] > sky[0] + 20);
    }
}

TEST_CASE("The rider is drawn on the board, and a restart does not smear the rider") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 800}, kinetra::Vec2{390, 844}}) {
        CAPTURE(size.x);
        Runtime runtime("Skatepark figure", static_cast<int>(size.x), static_cast<int>(size.y));
        runtime.reader().read_back(true);
        const auto session = skatepark::create_session({skatepark::testing::ground()}, {.place = {-9, 0}});
        const auto chest = [&] {
            session->render(runtime);
            for (const auto &piece : session->scene().moving)
                if (piece.surface.color.g == skatepark::look::shirt.g)
                    return piece.pose.position;
            FAIL("no shirt is drawn");
            return kinetra::Vec3{};
        };
        SyntheticInput input;
        input.press(Key::w);
        for (int i = 0; i < 90; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        input.release(Key::w);
        const auto riding = chest();
        const auto board = session->rider().state().board.pose().position;
        CHECK(kinetra::length(riding - board) < 1.8f);
        CHECK(riding.z > board.z + 0.8f);
        const kinetra::EyeCamera eye{session->eye(), runtime.camera.viewport};
        const auto at = eye.screen(riding - kinetra::Vec3{0, 0, 0.15f});
        REQUIRE(at);
        const auto shirt = runtime.reader().frame().pixel(static_cast<int>(at->x), static_cast<int>(at->y));
        CHECK(shirt[0] > shirt[2] + 40);
        input.tap(Key::r);
        session->advance(1.5 / skatepark::feel::ticks_per_second, input.next_frame(), runtime.camera);
        const auto start = session->rider().state().board.pose().position;
        REQUIRE(kinetra::length(start - board) > 2);
        CHECK(kinetra::length(chest() - start) < 1.8f);
    }
}

TEST_CASE("A rider who gets up is drawn beside the board at once, not on the way from where the rider lay") {
    Runtime runtime("Skatepark getting up", 640, 400);
    const auto session = skatepark::create_session(bank_down_to_a_wall(), on_the_bank);
    const auto stance = [&] { return session->rider().state().stance; };
    const auto board = [&] { return session->rider().state().board.pose().position; };
    SyntheticInput input;
    input.press(Key::w);
    for (int i = 0; i < 1200 && stance() != skatepark::Stance::fallen; ++i)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    input.release(Key::w);
    REQUIRE(stance() == skatepark::Stance::fallen);
    auto lay = board();
    for (int i = 0; i < 2400 && stance() == skatepark::Stance::fallen; ++i) {
        lay = board();
        session->advance(0.5 / skatepark::feel::ticks_per_second, input.next_frame(), runtime.camera);
    }
    REQUIRE(stance() == skatepark::Stance::riding);
    const float moved = kinetra::length(board() - lay);
    CAPTURE(moved);
    REQUIRE(moved > 2);
    session->render(runtime);
    int shirts = 0;
    for (const auto &piece : session->scene().moving)
        if (piece.surface.color.g == skatepark::look::shirt.g) {
            CHECK(kinetra::length(piece.pose.position - board()) < 1.8f);
            CHECK(kinetra::length(piece.pose.position - lay) > moved - 1.8f);
            ++shirts;
        }
    CHECK(shirts > 0);
}

TEST_CASE("TRICK with up in the air brings a drawn hand to the board, a plain jump does not") {
    for (const bool grabs : {true, false}) {
        CAPTURE(grabs);
        Runtime runtime("Skatepark grab", 640, 400);
        const auto session = skatepark::create_session({skatepark::testing::ground()}, {.place = {-9, 0}});
        SyntheticInput input;
        const auto run = [&](int frames) {
            for (int i = 0; i < frames; ++i)
                session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        };
        input.press(Key::w);
        run(40);
        input.release(Key::w);
        input.press(Key::space);
        run(24);
        input.release(Key::space);
        for (int i = 0; i < 30 && !session->rider().airborne(); ++i)
            run(1);
        REQUIRE(session->rider().airborne());
        if (grabs) {
            input.press(Key::w);
            input.press(Key::f);
        }
        float nearest = 10;
        for (int i = 0; i < 30 && session->rider().airborne(); ++i) {
            run(1);
            session->render(runtime);
            const auto board = session->rider().state().board.pose().position;
            for (const auto &piece : session->scene().moving)
                if (piece.surface.color.g == skatepark::look::skin.g)
                    for (const auto &vertex : piece.mesh->mesh().vertices)
                        nearest = std::min(
                            nearest, kinetra::length(kinetra::to_world(piece.pose, vertex.position) - board));
        }
        CHECK((nearest < 0.2f) == grabs);
    }
}

TEST_CASE("A restart in the middle of a grab puts both hands back at the rider's sides at once") {
    Runtime runtime("Skatepark restart in a grab", 640, 400);
    const auto session = skatepark::create_session({skatepark::testing::ground()}, {.place = {-9, 0}});
    SyntheticInput input;
    const auto hand_to_board = [&] {
        session->render(runtime);
        const auto board = session->rider().state().board.pose().position;
        float nearest = 10;
        for (const auto &piece : session->scene().moving)
            if (piece.surface.color.g == skatepark::look::skin.g)
                for (const auto &vertex : piece.mesh->mesh().vertices)
                    nearest = std::min(
                        nearest, kinetra::length(kinetra::to_world(piece.pose, vertex.position) - board));
        return nearest;
    };
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    const float standing = hand_to_board();
    input.press(Key::w);
    run(40);
    input.press(Key::space);
    run(24);
    input.release(Key::space);
    for (int i = 0; i < 30 && !session->rider().airborne(); ++i)
        run(1);
    input.press(Key::f);
    for (int i = 0; i < 30 && session->rider().airborne() && hand_to_board() >= 0.2f; ++i)
        run(1);
    REQUIRE(hand_to_board() < 0.2f);
    input.release(Key::w);
    input.release(Key::f);
    input.tap(Key::r);
    run(1);
    CHECK(hand_to_board() == doctest::Approx(standing).epsilon(0.1));
}

TEST_CASE("The rider is left out of the picture while a wall pushes the camera into the body") {
    Runtime runtime("Skatepark camera at a wall", 640, 400);
    const auto session = skatepark::create_session({skatepark::testing::ground(),
                                                    {.kind = skatepark::PartKind::platform,
                                                     .place = {-3.6f, 0},
                                                     .sizes = {{skatepark::Size::length, 6},
                                                               {skatepark::Size::width, 10},
                                                               {skatepark::Size::height, 2.5f}}}},
                                                   {.place = {0, 0}});
    SyntheticInput input;
    const auto shirts = [&] {
        session->render(runtime);
        return std::ranges::count_if(session->scene().moving, [](const auto &piece) {
            return piece.surface.color.g == skatepark::look::shirt.g;
        });
    };
    const auto from_the_chest = [&] {
        return kinetra::length(session->eye().place -
                               (session->rider().state().board.pose().position + kinetra::Vec3{0, 0, 1}));
    };
    int hidden = 0;
    for (int i = 0; i < 60; ++i) {
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        hidden += shirts() == 0;
    }
    CHECK(hidden > 0);
    input.press(Key::w);
    for (int i = 0; i < 180; ++i)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    REQUIRE(from_the_chest() > 2);
    CHECK(shirts() > 0);
}

TEST_CASE("The open sky worked out in the first seconds darkens what lies under the concrete's edges") {
    Runtime runtime("Skatepark sky", 640, 400);
    runtime.reader().read_back(true);
    const auto session = skatepark::create_session({skatepark::testing::ground(20, 20),
                                                    {.kind = skatepark::PartKind::platform,
                                                     .place = {3, 0},
                                                     .sizes = {{skatepark::Size::length, 4},
                                                               {skatepark::Size::width, 8},
                                                               {skatepark::Size::height, 2}}}},
                                                   {.place = {-5, 0}});
    SyntheticInput input;
    session->advance(0, input.next_frame(), runtime.camera);
    const auto foot = [&] {
        session->render(runtime);
        const kinetra::EyeCamera eye{session->eye(), runtime.camera.viewport};
        const auto at = eye.screen({0.9f, 0, 0});
        REQUIRE(at);
        return brightness(runtime.reader().frame().pixel(static_cast<int>(at->x), static_cast<int>(at->y)));
    };
    const int before = foot();
    const auto first = session->scene().fixed.front().mesh;
    for (int i = 0; i < 2000 && session->scene().fixed.front().mesh == first; ++i)
        session->advance(0, input.next_frame(), runtime.camera);
    CHECK(foot() < before);
}

TEST_CASE("Keys ride, pause and restart, and the strip tells speed and state") {
    Runtime runtime("Skatepark ride", 1280, 800);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto run = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    const auto shown = [&](std::string_view text) {
        for (const auto &row : session->strip())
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

TEST_CASE("On the map the rider is drawn where the rider is, riding and fallen in another color") {
    Runtime runtime("Skatepark rider", 1280, 800);
    runtime.reader().read_back(true);
    const auto session = skatepark::create_session(bank_down_to_a_wall(), on_the_bank);
    const auto &state = session->rider().state();
    SyntheticInput input;
    const auto marker = [&] {
        session->render(runtime);
        return seen_at(runtime, {state.board.position.x, state.board.position.y});
    };
    look_from_above(*session, runtime, input);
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
    const skatepark::Spot aside{.place = {11, 11}};
    const auto alone = skatepark::create_session(park, aside);
    CHECK(alone->others().count() == 0);
    const auto session = skatepark::create_session(park, aside, {}, 4);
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
        skatepark::create_session(skatepark::reference_park(), skatepark::reference_start(), {}, 4);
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
    const auto session = skatepark::create_session({}, {}, {}, 8);
    CHECK(session->others().count() == 0);
    SyntheticInput input;
    session->advance(0.1, input.next_frame(), runtime.camera);
    CHECK_NOTHROW(session->render(runtime));
}

TEST_CASE("On the map trees and houses are drawn where a rider would hit them") {
    const skatepark::Park park{skatepark::testing::ground(60, 60)};
    const auto around = skatepark::surroundings(park);
    const auto shows = [&](kinetra::Vec2 from, kinetra::Vec2 at, kinetra::Color color) {
        Runtime runtime("Skatepark map around", 1280, 800);
        runtime.reader().read_back(true);
        const auto session = skatepark::create_session(park, {.place = from});
        SyntheticInput input;
        look_from_above(*session, runtime, input);
        session->render(runtime);
        const auto seen = seen_at(runtime, at);
        CHECK(std::abs(seen[0] - color.r * 255) < 6);
        CHECK(std::abs(seen[1] - color.g * 255) < 6);
        CHECK(std::abs(seen[2] - color.b * 255) < 6);
    };
    const auto &tree = around.trees.front();
    const kinetra::Vec2 foot{tree.foot.x, tree.foot.y}, outward{0, -1};
    REQUIRE(foot.y < -30);
    const auto leaves = tree.slender ? skatepark::look::dark_leaves : skatepark::look::leaves;
    shows(foot + outward * (tree.crown + 2), foot, skatepark::look::bark);
    shows(foot + outward * (tree.crown + 2), foot - outward * (tree.crown * 0.8f), leaves);
    const auto &house = around.houses.front();
    const kinetra::Vec2 middle{house.pose.position.x, house.pose.position.y};
    REQUIRE(middle.y < -100);
    const auto beside = middle + outward * (house.half.y + 3);
    shows(beside, middle, skatepark::look::walls);
    const kinetra::Vec2 inward{middle.x < 0 ? house.half.x : -house.half.x, 0};
    shows(beside, middle + inward * 0.9f, skatepark::look::walls);
    shows(beside, middle + inward * 1.1f, skatepark::park_surroundings);
}

TEST_CASE("On the map a trunk is seen through the crown of the tree beside it") {
    const auto park = skatepark::reference_park();
    const auto trees = skatepark::surroundings(park).trees;
    const auto place = [](const skatepark::Tree &tree) { return kinetra::Vec2{tree.foot.x, tree.foot.y}; };
    const auto covered = std::ranges::find_if(trees, [&](const auto &tree) {
        return std::any_of(trees.begin() + (&tree - trees.data()) + 1, trees.end(), [&](const auto &later) {
            return kinetra::length(place(later) - place(tree)) + tree.trunk_radius() < later.crown;
        });
    });
    REQUIRE(covered != trees.end());
    const auto foot = place(*covered);
    const auto away = foot - skatepark::park_extent(park).center();
    Runtime runtime("Skatepark map trunk", 1280, 800);
    runtime.reader().read_back(true);
    const auto session = skatepark::create_session(park, {.place = foot + kinetra::normalized(away) * 9});
    SyntheticInput input;
    look_from_above(*session, runtime, input);
    session->render(runtime);
    const auto seen = seen_at(runtime, foot);
    CHECK(std::abs(seen[0] - skatepark::look::bark.r * 255) < 6);
    CHECK(std::abs(seen[1] - skatepark::look::bark.g * 255) < 6);
    CHECK(std::abs(seen[2] - skatepark::look::bark.b * 255) < 6);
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
        const auto session = skatepark::create_session({bowl}, beside({bowl}));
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
        const auto session = skatepark::create_session(park, beside(park));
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
        const auto session = skatepark::create_session({part}, beside({part}));
        SyntheticInput input;
        look_from_above(*session, runtime, input);
        session->render(runtime);
        const auto free = seen_at(runtime, {-1.75f, 2});
        CHECK(seen_at(runtime, {-1, 1}) != free);
        CHECK(seen_at(runtime, {1.5f, 0}) != free);
        CHECK((seen_at(runtime, {-1.75f, 0.5f}) != free) == (skatepark::pieces(part).size() == 3));
    }
}

TEST_CASE("A kickflip shows the board upside down for a moment, under a rider and a camera that stay level") {
    Runtime runtime("Skatepark kickflip", 640, 480);
    const auto session = skatepark::create_session({skatepark::testing::ground()}, {.place = {-20, 0}});
    SyntheticInput input;
    const auto frames = [&](int count) {
        for (int i = 0; i < count; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    const auto height_of = [](const kinetra::Quaternion &rotation) {
        return kinetra::rotated({0, 0, 1}, rotation).z;
    };
    input.press(Key::w);
    frames(60);
    input.release(Key::w);
    input.press(Key::space);
    frames(24);
    input.release(Key::space);
    input.press(Key::a);
    input.press(Key::f);
    float deck = 1, physical = 1;
    for (int i = 0; i < 60; ++i) {
        frames(1);
        session->render(runtime);
        deck = std::min(deck, height_of(session->scene().moving.front().pose.rotation));
        physical = std::min(physical, height_of(session->rider().state().board.rotation));
    }
    CHECK(deck < -0.8f);
    CHECK(physical > 0.8f);
    CHECK(session->rider().state().tricks.last.kind == skatepark::Trick::kickflip);
    CHECK(height_of(session->scene().moving.front().pose.rotation) > 0.99f);
}

TEST_CASE("The part that follows the pointer is blue where it fits and red where it does not, and a click "
          "draws it") {
    Runtime runtime("Skatepark building", 1280, 800);
    runtime.reader().read_back(true);
    const skatepark::Part ground{.kind = skatepark::PartKind::ground,
                                 .surface = skatepark::Surface::asphalt,
                                 .sizes = {{skatepark::Size::length, 40}, {skatepark::Size::width, 40}}};
    const auto session = skatepark::create_session({ground}, {.place = {-9, 0}});
    SyntheticInput input;
    const auto frames = [&](int count) {
        for (int i = 0; i < count; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    input.tap(Key::b);
    frames(90);
    REQUIRE(session->build().open());
    const auto platform = std::ranges::find(skatepark::parts_on_offer(), skatepark::PartKind::platform,
                                            &skatepark::Part::kind) -
                          skatepark::parts_on_offer().begin();
    while (session->build().tool() != static_cast<std::size_t>(platform) + 1) {
        input.tap(Key::e);
        frames(1);
    }
    const kinetra::Vec2 pointer{640, 380};
    const auto seen = [&] {
        session->render(runtime);
        return runtime.reader().frame().pixel(static_cast<int>(pointer.x), static_cast<int>(pointer.y));
    };
    input.move_to(pointer);
    frames(2);
    REQUIRE(session->build().attempt()->allowed());
    const auto fits = seen();
    CHECK(fits[2] > fits[0] + 20);
    input.click();
    frames(1);
    REQUIRE(session->park().size() == 2);
    const auto placed = seen();
    CHECK(std::abs(placed[2] - placed[0]) < 30);
    CHECK(brightness(placed) != brightness(fits));
    input.move_to(pointer + kinetra::Vec2{4, 4});
    frames(2);
    REQUIRE_FALSE(session->build().attempt()->allowed());
    const auto refused = seen();
    CHECK(refused[0] > refused[2] + 20);
}

namespace {

struct Cost {
    std::size_t draws{}, triangles{}, bytes{};
};

Cost cost_of(const kinetra::LitScene &scene) {
    constexpr std::size_t sky = 1, park = 1, depth_bytes = 2, color_bytes = 4;
    Cost cost{.draws = sky + park};
    const bool shadows = scene.shadows.moving_pixels > 0;
    const auto triangles = [](const kinetra::LitPiece &piece) {
        return piece.mesh->mesh().indices.size() / 3;
    };
    for (const auto &piece : scene.fixed)
        cost.triangles += triangles(piece);
    std::map<std::pair<const kinetra::LitMesh *, bool>, int> shapes;
    for (const auto &piece : scene.moving) {
        const bool casts = shadows && piece.surface.color.a >= 1;
        cost.triangles += triangles(piece) * (casts ? 2 : 1);
        const bool two_passes = casts || piece.surface.color.a < 1;
        if (shapes[{piece.mesh.get(), casts}]++ == 0)
            cost.draws += two_passes ? 2 : 1;
    }
    const auto square = [](int pixels) {
        const auto side = static_cast<std::size_t>(pixels);
        return side * side;
    };
    cost.bytes = depth_bytes * (square(scene.shadows.fixed_pixels) + square(scene.shadows.moving_pixels)) +
                 color_bytes * square(scene.murals->width()) * 4 / 3;
    return cost;
}

struct Looker {
    explicit Looker(kinetra::Vec2 size)
        : runtime("Skatepark look", static_cast<int>(size.x), static_cast<int>(size.y)),
          session(skatepark::create_session(skatepark::reference_park(), skatepark::reference_start())) {
        runtime.reader().read_back(true);
        frame();
    }
    void frame() { session->advance(1.0 / 60, input.next_frame(), runtime.camera); }
    void choose(std::string_view card, float from_right) {
        input.tap(Key::control);
        frame();
        frame();
        for (const auto &entry : session->explained().entries())
            if (entry.card == card) {
                const auto right =
                    entry.rect.corner + kinetra::Vec2{entry.rect.size.x, entry.rect.size.y / 2};
                input.move_to(right - kinetra::Vec2{from_right, 0}).click();
                break;
            }
        frame();
        frame();
        input.tap(Key::control);
        frame();
        frame();
    }
    long light() {
        session->render(runtime);
        long sum = 0;
        for (int x = 20; x < 620; x += 20)
            for (int y = 60; y < 460; y += 20)
                sum += brightness(runtime.reader().frame().pixel(x, y));
        return sum;
    }

    Runtime runtime;
    std::unique_ptr<skatepark::RideSession> session;
    SyntheticInput input;
};

PFNGLTEXIMAGE2DPROC real_tex_image;

void APIENTRY no_depth_texture(GLenum target, GLint level, GLint format, GLsizei across, GLsizei up,
                               GLint border, GLenum layout, GLenum type, const void *data) {
    if (format == GL_DEPTH_COMPONENT16)
        across = -1;
    real_tex_image(target, level, format, across, up, border, layout, type, data);
}

struct RefusedShadowMaps {
    explicit RefusedShadowMaps(PFNGLTEXIMAGE2DPROC refusal = no_depth_texture) {
        real_tex_image = glad_glTexImage2D;
        glad_glTexImage2D = refusal;
    }
    ~RefusedShadowMaps() { glad_glTexImage2D = real_tex_image; }
    RefusedShadowMaps(const RefusedShadowMaps &) = delete;
    RefusedShadowMaps &operator=(const RefusedShadowMaps &) = delete;
};

bool is_oval(const kinetra::LitPiece &piece) {
    const auto &color = piece.surface.color;
    const auto &shadow = skatepark::look::board_shadow;
    return color.a < 1 && color.r == shadow.r && color.g == shadow.g && color.b == shadow.b;
}

std::ptrdiff_t ovals(const kinetra::LitScene &scene) {
    return std::ranges::count_if(scene.moving, is_oval);
}

}

TEST_CASE("The whole look with eight riders on boards stays within a phone's budget, whatever is chosen") {
    Looker looker({640, 480});
    const auto place = skatepark::park_scene(skatepark::reference_park());
    const skatepark::SkateboardModel boards;
    const skatepark::RiderModel riders;
    for (const char *setting : {"", "skatepark.settings.shadows", "skatepark.settings.fine_grain"}) {
        CAPTURE(setting);
        if (*setting)
            looker.choose(setting, 26);
        looker.session->render(looker.runtime);
        auto scene = looker.session->scene();
        scene.moving.clear();
        for (int rider = 0; rider < 8; ++rider) {
            const skatepark::Rider rides(place.scene, skatepark::reference_start());
            const auto board = skatepark::BoardMotion(rides.state().board).seen(1);
            boards.show(board, 1, scene.moving);
            riders.show(skatepark::RiderFigure(place.scene, rides.state()).pose(), 1, scene.moving);
            if (scene.shadows.moving_pixels == 0)
                boards.show_shadow(place.scene, board, scene.moving);
        }
        const auto cost = cost_of(scene);
        MESSAGE(cost.draws << " draws, " << cost.triangles << " triangles, " << cost.bytes << " bytes");
        CHECK(cost.draws <= 40);
        CHECK(cost.triangles < 150000);
        CHECK(cost.bytes <= 16 * 1024 * 1024);
        looker.runtime.begin(scene.light.horizon);
        looker.runtime.draw(scene, kinetra::EyeCamera{looker.session->eye(), looker.runtime.camera.viewport});
    }
}

TEST_CASE("Hour, shadows and fine grain are chosen in the settings, and each choice draws") {
    Looker looker({640, 480});
    const long afternoon = looker.light();
    const auto &scene = looker.session->scene();
    const float sun = scene.light.toward_sun.x;
    CHECK(sun > 0);
    looker.choose("skatepark.settings.hour", 26);
    CHECK(scene.light.toward_sun.x < 0);
    const long evening = looker.light();
    CHECK(evening < afternoon);
    CHECK(scene.fixed.back().surface.color.r == skatepark::look::lamplight.r);
    REQUIRE(scene.fine_grain);
    looker.choose("skatepark.settings.fine_grain", 80);
    CHECK_FALSE(scene.fine_grain);
    CHECK(looker.light() != evening);
    const auto pieces = scene.moving.size();
    looker.choose("skatepark.settings.shadows", 26);
    CHECK(scene.shadows.moving_pixels == 0);
    (void)looker.light();
    CHECK(scene.moving.size() > pieces);
}

TEST_CASE("The oval lies under the board from the frame after the device refuses the cast shadows") {
    Looker looker({640, 480});
    const auto &scene = looker.session->scene();
    REQUIRE(scene.shadows.moving_pixels > 0);
    const auto picture = [&] {
        looker.session->render(looker.runtime);
        return looker.runtime.reader().frame().rgba;
    };
    SUBCASE("a device that draws them") {
        for (int frame = 0; frame < 3; ++frame) {
            (void)picture();
            CHECK(looker.runtime.renderer().shadows_available());
            CHECK(ovals(scene) == 0);
        }
    }
    SUBCASE("a device that refuses them") {
        const RefusedShadowMaps refused;
        const auto bare = picture();
        CHECK(ovals(scene) == 0);
        const bool darkened = picture() != bare;
        REQUIRE_FALSE(looker.runtime.renderer().shadows_available());
        REQUIRE(scene.shadows.moving_pixels > 0);
        const auto drawn = ovals(scene);
        CHECK(drawn > 0);
        CHECK(darkened);
        looker.choose("skatepark.settings.shadows", 26);
        REQUIRE(scene.shadows.moving_pixels == 0);
        (void)picture();
        CHECK(ovals(scene) == drawn);
    }
}

namespace {

void APIENTRY no_wide_depth_texture(GLenum target, GLint level, GLint format, GLsizei across, GLsizei up,
                                    GLint border, GLenum layout, GLenum type, const void *data) {
    if (format == GL_DEPTH_COMPONENT16 && across > skatepark::look::fixed_shadow_pixels / 2)
        across = -1;
    real_tex_image(target, level, format, across, up, border, layout, type, data);
}

}

TEST_CASE("Where the device refuses cast shadows, the oval stays on the ground under a board in the air") {
    Runtime runtime("Skatepark oval in the air", 320, 200);
    const auto session = skatepark::create_session({skatepark::testing::ground()}, {.place = {-20, 0}});
    SyntheticInput input;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    };
    const RefusedShadowMaps refused;
    input.press(Key::w);
    run(90);
    session->render(runtime);
    REQUIRE_FALSE(runtime.renderer().shadows_available());
    input.release(Key::w);
    input.press(Key::space);
    run(24);
    input.release(Key::space);
    float highest = 0;
    for (int i = 0; i < 60; ++i) {
        run(1);
        session->render(runtime);
        const auto &scene = session->scene();
        REQUIRE(scene.shadows.moving_pixels > 0);
        REQUIRE(ovals(scene) > 0);
        const auto board = scene.moving.front().pose.position;
        highest = std::max(highest, board.z);
        for (const auto &piece : scene.moving)
            if (is_oval(piece)) {
                CHECK(piece.pose.position.z == doctest::Approx(0).epsilon(0.02));
                CHECK(std::abs(piece.pose.position.x - board.x) < 0.6f);
                CHECK(std::abs(piece.pose.position.y - board.y) < 0.6f);
            }
    }
    CHECK(highest > 0.3f);
}

TEST_CASE("While building, the board has the oval only where the device refuses cast shadows") {
    Looker looker({640, 480});
    const auto &scene = looker.session->scene();
    looker.input.tap(Key::b);
    for (int frame = 0; frame < 90; ++frame)
        looker.frame();
    REQUIRE(looker.session->build().open());
    REQUIRE(scene.shadows.moving_pixels > 0);
    const auto drawn = [&] {
        looker.session->render(looker.runtime);
        return ovals(scene);
    };
    SUBCASE("a device that draws them") {
        CHECK(drawn() == 0);
        CHECK(drawn() == 0);
    }
    SUBCASE("a device that refuses them") {
        const RefusedShadowMaps refused;
        CHECK(drawn() == 0);
        CHECK(drawn() > 0);
    }
}

TEST_CASE(
    "A device that draws half shadows and refuses full ones has the oval from then on, at every choice") {
    Looker looker({640, 480});
    const auto &scene = looker.session->scene();
    const auto choose = [&](int fixed_pixels) {
        for (float from_right = 26; from_right < 200 && scene.shadows.fixed_pixels != fixed_pixels;
             from_right += 10)
            looker.choose("skatepark.settings.shadows", from_right);
        REQUIRE(scene.shadows.fixed_pixels == fixed_pixels);
    };
    const auto drawn = [&] {
        looker.session->render(looker.runtime);
        return ovals(scene);
    };
    constexpr int full = skatepark::look::fixed_shadow_pixels, half = full / 2;
    const RefusedShadowMaps refused(no_wide_depth_texture);
    choose(half);
    CHECK(drawn() == 0);
    CHECK(drawn() == 0);
    choose(full);
    CHECK(drawn() == 0);
    const auto oval = drawn();
    CHECK(oval > 0);
    for (const int pixels : {half, 0, full}) {
        CAPTURE(pixels);
        choose(pixels);
        CHECK(drawn() == oval);
    }
}

TEST_CASE("A ride opened in a window that refused cast shadows has the oval in its first picture") {
    Looker looker({640, 480});
    const RefusedShadowMaps refused;
    looker.session->render(looker.runtime);
    REQUIRE_FALSE(looker.runtime.renderer().shadows_available());
    looker.session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    looker.frame();
    looker.session->render(looker.runtime);
    REQUIRE(looker.session->scene().shadows.moving_pixels > 0);
    CHECK(ovals(looker.session->scene()) > 0);
}

TEST_CASE("In WATCH every rider has the oval where the device refuses cast shadows, and nowhere else") {
    Looker looker({640, 480});
    const auto watch = [&]() -> const kinetra::LitScene & {
        looker.input.tap(Key::v);
        looker.frame();
        looker.frame();
        REQUIRE(looker.session->watch());
        return looker.session->watch()->scene();
    };
    const auto drawn = [&](const kinetra::LitScene &scene) {
        looker.session->render(looker.runtime);
        return ovals(scene);
    };
    const auto riders = [&] {
        return static_cast<std::ptrdiff_t>(looker.session->watch()->riders().count());
    };
    SUBCASE("a device that draws them") {
        const auto &scene = watch();
        for (int frame = 0; frame < 3; ++frame) {
            CHECK(drawn(scene) == 0);
            looker.frame();
        }
    }
    SUBCASE("a device that refuses them in WATCH") {
        const auto &scene = watch();
        const RefusedShadowMaps refused;
        CHECK(drawn(scene) == 0);
        for (int frame = 0; frame < 3; ++frame) {
            CHECK(drawn(scene) >= riders());
            looker.frame();
        }
    }
    SUBCASE("a device that refused them in the ride before") {
        const RefusedShadowMaps refused;
        looker.session->render(looker.runtime);
        REQUIRE_FALSE(looker.runtime.renderer().shadows_available());
        const auto &scene = watch();
        REQUIRE(scene.shadows.moving_pixels > 0);
        CHECK(drawn(scene) >= riders());
    }
}

TEST_CASE("The first touch brings half shadows and no fine grain, and the rider may choose otherwise") {
    Looker looker({390, 844});
    const auto &scene = looker.session->scene();
    CHECK(scene.fine_grain);
    looker.input.touch_tap(1, {195, 300});
    looker.frame();
    looker.frame();
    CHECK_FALSE(scene.fine_grain);
    CHECK(scene.shadows.fixed_pixels == skatepark::look::fixed_shadow_pixels / 2);
    looker.choose("skatepark.settings.fine_grain", 80);
    looker.input.touch_tap(1, {195, 300});
    looker.frame();
    looker.frame();
    CHECK(scene.fine_grain);
}

TEST_CASE("The soft spot is drawn with the shadows off, and with half shadows as little as with full ones") {
    Looker looker({640, 480});
    const auto &scene = looker.session->scene();
    const auto drawn = [&] {
        looker.session->render(looker.runtime);
        return scene.moving.size();
    };
    REQUIRE(scene.shadows.fixed_pixels == skatepark::look::fixed_shadow_pixels);
    const auto full = drawn();
    for (float from_right = 26;
         from_right < 200 && scene.shadows.fixed_pixels != skatepark::look::fixed_shadow_pixels / 2;
         from_right += 10)
        looker.choose("skatepark.settings.shadows", from_right);
    REQUIRE(scene.shadows.fixed_pixels == skatepark::look::fixed_shadow_pixels / 2);
    CHECK(drawn() == full);
    looker.choose("skatepark.settings.shadows", 26);
    REQUIRE(scene.shadows.fixed_pixels == 0);
    CHECK(drawn() > full);
}

TEST_CASE("Each detail draws the same park, and brings the soft spot only with the shadows off") {
    const auto drawn_at_each = [](bool shadows) {
        Looker looker({640, 480});
        const auto &scene = looker.session->scene();
        if (!shadows)
            looker.choose("skatepark.settings.shadows", 26);
        REQUIRE((scene.shadows.moving_pixels > 0) == shadows);
        const long full = looker.light();
        const auto pieces = scene.moving.size();
        std::set<float> scales{scene.resolution.scale};
        for (const float from_right : {62.f, 26.f}) {
            CAPTURE(from_right);
            looker.choose("skatepark.settings.detail", from_right);
            scales.insert(scene.resolution.scale);
            const long light = looker.light();
            CHECK(light != full);
            CHECK(std::abs(light - full) < full / 50);
            CHECK(scene.moving.size() == pieces);
            CHECK((scene.shadows.moving_pixels > 0) == shadows);
        }
        CHECK(scales == std::set<float>{0.5f, 0.75f, 1});
        return pieces;
    };
    CHECK(drawn_at_each(false) > drawn_at_each(true));
}

namespace {

struct DetailLooker : Looker {
    explicit DetailLooker(float scale) : Looker({640, 480}), scale_(scale) {
        choose("skatepark.settings.detail", 26);
        REQUIRE(scene().resolution.scale == 0.5f);
        find("skatepark.settings.detail", [&] { return scene().resolution.scale == scale; });
    }
    const kinetra::LitScene &scene() const {
        return session->watch() ? session->watch()->scene() : session->scene();
    }
    std::ptrdiff_t watch() {
        input.tap(Key::v);
        frame();
        frame();
        REQUIRE(session->watch());
        return static_cast<std::ptrdiff_t>(session->watch()->riders().count());
    }
    void cast(int pixels) {
        find("skatepark.settings.shadows", [&] { return scene().shadows.fixed_pixels == pixels; });
    }
    auto picture() {
        session->render(runtime);
        REQUIRE(scene().resolution.scale == scale_);
        return runtime.reader().frame().rgba;
    }
    std::ptrdiff_t oval() {
        (void)picture();
        return ovals(scene());
    }

  private:
    template <class Chosen> void find(std::string_view card, const Chosen &chosen) {
        for (float from_right = 26; from_right < 200 && !chosen(); from_right += 10)
            choose(card, from_right);
        REQUIRE(chosen());
    }

    float scale_;
};

constexpr std::array detail_scales{1.f, 0.75f, 0.5f};

}

TEST_CASE("At every detail a device that casts shadows has the oval with SHADOWS OFF only") {
    constexpr int full = skatepark::look::fixed_shadow_pixels;
    for (const float scale : detail_scales) {
        CAPTURE(scale);
        DetailLooker looker(scale);
        CHECK(looker.oval() == 0);
        looker.cast(full / 2);
        CHECK(looker.oval() == 0);
        looker.cast(0);
        CHECK(looker.oval() > 0);
        looker.cast(full);
        CHECK(looker.oval() == 0);
        CHECK(looker.oval() == 0);
        CHECK(looker.runtime.renderer().shadows_available());
    }
}

TEST_CASE("At every detail a device that refuses the cast shadows has the oval, whatever SHADOWS says") {
    constexpr int full = skatepark::look::fixed_shadow_pixels;
    for (const float scale : detail_scales) {
        CAPTURE(scale);
        DetailLooker looker(scale);
        const RefusedShadowMaps refused;
        const auto bare = looker.picture();
        CHECK(ovals(looker.scene()) == 0);
        const auto darkened = looker.picture();
        REQUIRE_FALSE(looker.runtime.renderer().shadows_available());
        CHECK(darkened != bare);
        const auto drawn = ovals(looker.scene());
        CHECK(drawn > 0);
        for (const int pixels : {full / 2, 0, full}) {
            CAPTURE(pixels);
            looker.cast(pixels);
            CHECK(looker.oval() == drawn);
        }
    }
}

TEST_CASE(
    "At every detail a device that casts shadows has the riders' ovals in WATCH with SHADOWS OFF only") {
    constexpr int full = skatepark::look::fixed_shadow_pixels;
    for (const float scale : detail_scales) {
        CAPTURE(scale);
        DetailLooker looker(scale);
        const auto riders = looker.watch();
        REQUIRE(riders > 1);
        CHECK(looker.oval() == 0);
        looker.cast(full / 2);
        CHECK(looker.oval() == 0);
        looker.cast(0);
        CHECK(looker.oval() >= riders);
        looker.cast(full);
        CHECK(looker.oval() == 0);
        CHECK(looker.oval() == 0);
        CHECK(looker.runtime.renderer().shadows_available());
    }
}

TEST_CASE("At every detail a device that refuses the cast shadows has the riders' ovals in WATCH") {
    constexpr int full = skatepark::look::fixed_shadow_pixels;
    for (const float scale : detail_scales) {
        CAPTURE(scale);
        DetailLooker looker(scale);
        const auto riders = looker.watch();
        REQUIRE(riders > 1);
        const RefusedShadowMaps refused;
        CHECK(looker.oval() == 0);
        CHECK(looker.oval() >= riders);
        REQUIRE_FALSE(looker.runtime.renderer().shadows_available());
        for (const int pixels : {full / 2, 0, full}) {
            CAPTURE(pixels);
            looker.cast(pixels);
            CHECK(looker.oval() >= riders);
        }
    }
}

TEST_CASE("The oval of a device that refuses the cast shadows stays when slow frames lower the detail") {
    Looker looker({640, 480});
    const auto &scene = looker.session->scene();
    const RefusedShadowMaps refused;
    const auto drawn = [&] {
        looker.session->render(looker.runtime);
        return ovals(scene);
    };
    CHECK(drawn() == 0);
    const auto oval = drawn();
    REQUIRE(oval > 0);
    REQUIRE(scene.resolution.scale == 1);
    looker.input.tap(Key::p);
    for (int frame = 0; frame < 5000 && !looker.session->model().shaded(); ++frame)
        looker.frame();
    REQUIRE(looker.session->paused());
    for (int frame = 0; frame < 35; ++frame)
        looker.session->advance(0.272, looker.input.next_frame(), looker.runtime.camera);
    REQUIRE(scene.resolution.scale == 0.5f);
    CHECK(drawn() == oval);
}

TEST_CASE("Slow frames change the picture that is drawn, and back on full detail it is the same as before") {
    Looker looker({640, 480});
    const auto &scene = looker.session->scene();
    looker.input.tap(Key::p);
    for (int frame = 0; frame < 5000 && !looker.session->model().shaded(); ++frame)
        looker.frame();
    REQUIRE(looker.session->model().shaded());
    REQUIRE(looker.session->paused());
    const long full = looker.light();
    const auto slow = [&](int frames) {
        for (int frame = 0; frame < frames; ++frame)
            looker.session->advance(0.272, looker.input.next_frame(), looker.runtime.camera);
    };
    slow(35);
    REQUIRE(scene.resolution.scale == 0.5f);
    CHECK(looker.light() != full);
    slow(60);
    REQUIRE(scene.resolution.scale == 1);
    CHECK(looker.light() == full);
}

TEST_CASE("The painting on a quarter is drawn upright: the water at its foot, the sun's rays above") {
    Runtime runtime("Skatepark mural", 960, 600);
    runtime.reader().read_back(true);
    const skatepark::Part quarter{.kind = skatepark::PartKind::quarter,
                                  .sizes = {{skatepark::Size::radius, 2},
                                            {skatepark::Size::height, 1.8f},
                                            {skatepark::Size::width, 4},
                                            {skatepark::Size::deck, 1}}};
    REQUIRE_FALSE(skatepark::size_problem(quarter));
    const skatepark::Park park{skatepark::testing::ground(30, 30), quarter};
    const auto session = skatepark::create_session(park, {.place = {6, 0}, .turn = 4});
    SyntheticInput input;
    for (int i = 0; i < 30; ++i)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto art = skatepark::canvas(skatepark::Art::sunburst);
    const auto painting = std::ranges::find_if(session->scene().fixed, [&](const auto &piece) {
        const auto &mural = piece.surface.mural;
        return mural && mural->image_corner.y * skatepark::mural_pixels == static_cast<float>(art.top) &&
               mural->image_corner.x * skatepark::mural_pixels == static_cast<float>(art.left);
    });
    REQUIRE(painting != session->scene().fixed.end());
    const auto mural = *painting->surface.mural;
    const auto place = skatepark::park_scene(park);
    const auto out = kinetra::normalized(kinetra::cross(mural.across, mural.up));
    const kinetra::EyeCamera eye{session->eye(), runtime.camera.viewport};
    const auto warmth = [&](kinetra::Vec2 at) {
        const auto flat = mural.center + mural.across * (at.x - 0.5f) + mural.up * (at.y - 0.5f);
        const auto hit = place.scene.cast({flat + out, -out}, 3);
        REQUIRE(hit);
        const auto seen = eye.screen(hit->point());
        REQUIRE(seen);
        const auto pixel =
            runtime.reader().frame().pixel(static_cast<int>(seen->x), static_cast<int>(seen->y));
        return pixel[0] - pixel[2];
    };
    for (const float across : {0.15f, 0.85f}) {
        CAPTURE(across);
        CHECK(warmth({across, 0.05f}) < 0);
        CHECK(warmth({across, 0.9f}) > 40);
    }
}

TEST_CASE("The player's parks are drawn over the builder, and the park is seen again after BACK") {
    Runtime runtime("Skatepark parks", 1280, 800);
    runtime.reader().read_back(true);
    const auto session = skatepark::create_session(skatepark::reference_park(), skatepark::reference_start());
    SyntheticInput input;
    const auto tapped = [&](Key key) {
        input.tap(key);
        for (int frame = 0; frame < 3; ++frame)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
        return runtime.reader().frame().rgba;
    };
    tapped(Key::b);
    for (int frame = 0; frame < 120; ++frame)
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    const auto building = tapped(Key::shift);
    const auto differing = [&](const std::vector<std::uint8_t> &one, const std::vector<std::uint8_t> &other) {
        std::size_t count = 0;
        for (std::size_t at = 0; at < one.size(); at += 4)
            if (std::abs(one[at] - other[at]) > 8)
                ++count;
        return count;
    };
    const auto list = tapped(Key::p);
    REQUIRE(session->parks().visible());
    CHECK(differing(building, list) > building.size() / 8);
    const auto moved = tapped(Key::down);
    CHECK(differing(list, moved) > 100);
    CHECK(session->parks().page() == skatepark::ParksPage::list);
    const auto back = tapped(Key::escape);
    REQUIRE_FALSE(session->parks().visible());
    CHECK(differing(building, back) < building.size() / 400);
}

TEST_CASE("In the played ride a flip turns the drawn board over, and one started late stays off the ground") {
    Runtime runtime("Skatepark flip", 320, 200);
    std::vector<kinetra::LitPiece> alone;
    skatepark::SkateboardModel{}.show({}, 1, alone);
    for (const auto side : {Key::a, Key::d}) {
        CAPTURE(int(side));
        int upside_down = 0, turned_low = 0;
        for (const int late : {0, 26, 28, 30, 32}) {
            CAPTURE(late);
            const auto session =
                skatepark::create_session({skatepark::testing::ground()}, {.place = {-20, 0}});
            SyntheticInput input;
            const auto run = [&](int frames) {
                for (int i = 0; i < frames; ++i)
                    session->advance(1.0 / 60, input.next_frame(), runtime.camera);
            };
            input.press(Key::w);
            run(90);
            input.release(Key::w);
            input.press(Key::space);
            run(24);
            input.release(Key::space);
            for (int i = 0; i < 30 && !session->rider().airborne(); ++i)
                run(1);
            REQUIRE(session->rider().airborne());
            run(late);
            input.press(Key::f);
            input.press(side);
            for (int i = 0; i < 40; ++i) {
                run(1);
                if (session->rider().state().stance == skatepark::Stance::fallen)
                    break;
                session->render(runtime);
                const auto &moving = session->scene().moving;
                REQUIRE(moving.size() >= alone.size());
                float low = 1;
                for (const auto &piece : std::span(moving).first(alone.size()))
                    for (const auto &vertex : piece.mesh->mesh().vertices)
                        low = std::min(low, kinetra::to_world(piece.pose, vertex.position).z);
                const float up = kinetra::rotated({0, 0, 1}, moving.front().pose.rotation).z;
                upside_down += up < -0.9f;
                turned_low += up < 0.95f && low < 0.05f;
                CHECK(low > -0.01f);
            }
        }
        CHECK(upside_down > 0);
        CHECK(turned_low > 0);
    }
}

TEST_CASE(
    "FRAME TIMES is drawn below the second row of buttons on a narrow phone, and changes nothing else") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{320, 568}, kinetra::Vec2{360, 640}}) {
        CAPTURE(size.x);
        Looker looker(size);
        for (const Key key : {Key::c, Key::p}) {
            looker.input.tap(key);
            looker.frame();
            looker.frame();
        }
        const auto picture = [&] {
            looker.input.move_to(size / 2);
            looker.frame();
            looker.session->render(looker.runtime);
            return looker.runtime.reader().frame();
        };
        const auto without = picture();
        looker.choose("skatepark.settings.frame_times", 26);
        const auto with = picture();
        kinetra::Vec2 low = size, high{};
        for (int y = 0; y < static_cast<int>(size.y); ++y)
            for (int x = 0; x < static_cast<int>(size.x); ++x)
                if (with.pixel(x, y) != without.pixel(x, y)) {
                    const kinetra::Vec2 at{static_cast<float>(x), static_cast<float>(y)};
                    low = {std::min(low.x, at.x), std::min(low.y, at.y)};
                    high = {std::max(high.x, at.x + 1), std::max(high.y, at.y + 1)};
                }
        const auto graph = kinetra::FrameTimeGraph::bounds(skatepark::ride_frame_times_origin(size));
        CHECK(low == graph.corner);
        CHECK(high == graph.corner + graph.size);
        for (const auto action : skatepark::screen_actions)
            CHECK(low.y >= skatepark::button_rect(action, size).bottom());
    }
}

TEST_CASE(
    "On a narrow phone FRAME TIMES is drawn under the bar in BUILD and WATCH, and lower again in RIDE") {
    constexpr int settling = 120;
    const kinetra::Vec2 size{320, 568};
    Looker looker(size);
    const auto tap = [&](Key key) {
        looker.input.tap(key);
        looker.frame();
        looker.frame();
    };
    const auto picture = [&] {
        looker.input.move_to(size / 2);
        for (int frame = 0; frame < settling; ++frame)
            looker.frame();
        looker.session->render(looker.runtime);
        return looker.runtime.reader().frame();
    };
    const auto shaded = [](const auto &one, const auto &other) {
        const auto [darker, lighter] = std::minmax({brightness(one), brightness(other)});
        return 3 * darker < 2 * lighter;
    };
    const auto drawn_below_the_bar = [&](float below) {
        const auto one = picture();
        looker.choose("skatepark.settings.frame_times", 26);
        const auto other = picture();
        const auto graph = kinetra::FrameTimeGraph::bounds(
            kinetra::FrameTimeGraph::origin(size) +
            kinetra::Vec2{0, kinetra::SettingsOverlay::toolbar_height + below});
        const int left = static_cast<int>(graph.corner.x), right = static_cast<int>(graph.right()) - 1;
        int first = -1, last = -1;
        for (int y = 0; y < static_cast<int>(size.y) / 2; ++y)
            if (shaded(one.pixel(left, y), other.pixel(left, y)) &&
                shaded(one.pixel(right, y), other.pixel(right, y))) {
                first = first < 0 ? y : first;
                last = y;
            }
        CHECK(first == static_cast<int>(graph.top()));
        CHECK(last == static_cast<int>(graph.bottom()) - 1);
    };
    tap(Key::c);
    tap(Key::p);
    tap(Key::b);
    REQUIRE(looker.session->build().open());
    drawn_below_the_bar(0);
    tap(Key::b);
    REQUIRE_FALSE(looker.session->build().open());
    drawn_below_the_bar(36);
    tap(Key::v);
    REQUIRE(looker.session->watch() != nullptr);
    tap(Key::p);
    drawn_below_the_bar(0);
    tap(Key::v);
    REQUIRE(looker.session->watch() == nullptr);
    drawn_below_the_bar(36);
}
