#include "watch_helpers.h"

#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/session.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using kinetra::Key;
using kinetra::Runtime;
using kinetra::Vec2;
using skatepark::testing::desktop;
using skatepark::testing::phone;

namespace {

struct Screen {
    explicit Screen(Vec2 size)
        : runtime("Skatepark watch", static_cast<int>(size.x), static_cast<int>(size.y)),
          session(skatepark::create_session(skatepark::reference_park(), skatepark::reference_start())) {
        runtime.reader().read_back(true);
        frames(2);
    }

    void frames(int count) {
        for (int i = 0; i < count; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
    }
    void tap(Key key) {
        input.tap(key);
        frames(3);
    }
    std::array<int, 3> at(Vec2 place) {
        const auto pixel =
            runtime.reader().frame().pixel(static_cast<int>(place.x), static_cast<int>(place.y));
        return {pixel[0], pixel[1], pixel[2]};
    }
    std::vector<std::uint8_t> picture() { return runtime.reader().frame().rgba; }

    Runtime runtime;
    std::unique_ptr<skatepark::RideSession> session;
    kinetra::SyntheticInput input;
};

std::size_t changed(const std::vector<std::uint8_t> &one, const std::vector<std::uint8_t> &other) {
    std::size_t pixels = 0;
    for (std::size_t i = 0; i + 3 < std::min(one.size(), other.size()); i += 4) {
        int apart = 0;
        for (std::size_t channel = 0; channel < 3; ++channel)
            apart = std::max(apart, std::abs(one[i + channel] - other[i + channel]));
        pixels += apart > 24;
    }
    return pixels;
}

}

TEST_CASE("The watched rider is drawn in the middle in a shirt of their own, and the next one in another") {
    for (const Vec2 size : {desktop, phone}) {
        CAPTURE(size.x);
        Screen screen(size);
        screen.tap(Key::v);
        REQUIRE(screen.session->watch());
        screen.tap(Key::p);
        for (std::size_t rider = 0; rider < 3; ++rider) {
            CAPTURE(rider);
            screen.frames(150);
            const auto *watch = screen.session->watch();
            REQUIRE(watch->chosen() == rider);
            const auto &body = watch->seen().at(rider).body;
            const auto eye = skatepark::eye_camera(watch->eye(), size);
            const auto chest = eye.screen(
                kinetra::lerp(body.at(skatepark::Joint::chest), body.at(skatepark::Joint::pelvis), 0.2f));
            REQUIRE(chest);
            CHECK(std::abs(chest->x - size.x / 2) < size.x / 5);
            CHECK(std::abs(chest->y - size.y / 2) < size.y / 4);
            const auto [red, green, blue] = screen.at(*chest);
            const auto shirt = skatepark::look::rider_shirts.at(rider);
            CHECK((red > blue + 25) == (shirt.r > shirt.b));
            CHECK((red > green + 25) == (shirt.r > shirt.g + 0.3f));
            screen.tap(Key::space);
        }
    }
}

TEST_CASE("Watching draws other pictures in each view, and the ride draws its own again after it") {
    Screen screen(desktop);
    const auto ride = screen.picture();
    screen.tap(Key::v);
    screen.tap(Key::p);
    screen.frames(60);
    const auto drone = screen.picture();
    screen.tap(Key::c);
    screen.input.press(Key::s);
    screen.frames(40);
    screen.input.release(Key::s);
    const auto free = screen.picture();
    screen.tap(Key::c);
    screen.frames(60);
    const auto behind = screen.picture();
    constexpr std::size_t much = 100000;
    CHECK(changed(ride, drone) > much);
    CHECK(changed(drone, free) > much);
    CHECK(changed(free, behind) > much);
    screen.tap(Key::v);
    REQUIRE_FALSE(screen.session->watch());
    const auto again = screen.picture();
    CHECK(changed(again, behind) > much);
    CHECK(changed(again, ride) < much / 4);
}
