#pragma once

#include "kinetra_lab/testing/touch_session.h"
#include "ride_helpers.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/appearance.h"
#include "skatepark/presentation/crowd.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/surroundings_model.h"
#include "skatepark/presentation/watch_screen.h"
#include "skatepark/presentation/watch_session.h"
#include "skatepark/surroundings.h"

#include <kinetra/simulation/random.h>
#include <kinetra/simulation/solid_scene.h>
#include <kinetra/view/eye_camera.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <random>
#include <string_view>
#include <utility>

namespace skatepark::testing {

inline constexpr kinetra::Vec2 desktop{1280, 800}, phone{390, 844}, phone_on_its_side{844, 390};

inline Park watched_park() {
    return {ground(26, 20),
            {.kind = PartKind::kicker,
             .surface = Surface::wood,
             .place = {-4, 3},
             .sizes = {{Size::length, 3}, {Size::width, 3}, {Size::height, 0.4f}, {Size::crest, 1.5f}}},
            {.kind = PartKind::pad,
             .place = {5, -3},
             .turn = 1,
             .sizes = {{Size::length, 2}, {Size::width, 2}, {Size::height, 0.2f}}}};
}

struct Lent {
    explicit Lent(const Park &made)
        : park(made), place(park_scene(park)), model(park), around(surroundings(park)) {}
    WatchedPark watched() { return {park, place, model, around, appearance, frame_times, nullptr}; }

    Park park;
    ParkScene place;
    ParkModel model;
    SurroundingsModel around;
    Appearance appearance;
    bool frame_times{};
};

struct Viewer {
    explicit Viewer(kinetra::Vec2 viewport = desktop, const Park &park = watched_park(),
                    const WatchStart &start = {.riders = 3})
        : lent(park), session(create_watch(lent.watched(), {}, start)), touch{*session, {}} {
        touch.camera.viewport = viewport;
        touch.frames();
    }

    void watch(double seconds) { touch.frames(static_cast<int>(seconds * 60)); }
    void tap(kinetra::Key key) {
        touch.input.tap(key);
        touch.frames();
    }
    void hold(kinetra::Key key, double seconds) {
        touch.input.press(key);
        watch(seconds);
        touch.input.release(key);
        touch.frames(1);
    }
    void click(kinetra::Vec2 at) {
        touch.input.move_to(at).click();
        touch.frames();
    }
    void finger(kinetra::Vec2 at) {
        touch.input.touch_tap(3, at);
        touch.frames();
    }
    void show(WatchView view) {
        while (session->view() != view)
            tap(kinetra::Key::c);
    }
    void stop() {
        if (!session->paused())
            tap(kinetra::Key::p);
    }
    kinetra::EyeCamera eye() const { return eye_camera(session->eye(), touch.camera.viewport); }
    kinetra::Vec2 button(WatchAction action) const {
        return watch_button_rect(action, touch.camera.viewport).center();
    }
    bool shown(std::string_view text) const {
        for (const auto &row : session->strip())
            for (const auto &item : row)
                if (item.value.find(text) != std::string::npos || item.name.find(text) != std::string::npos)
                    return true;
        return false;
    }
    std::size_t unexplained() const {
        return kinetra::ui::unexplained(session->explained(), session->cards()).size();
    }

    Lent lent;
    std::unique_ptr<WatchSession> session;
    kinetra_lab::testing::TouchSession touch;
};

struct Player {
    explicit Player(kinetra::Vec2 viewport = desktop,
                    const std::shared_ptr<kinetra_lab::GuideMemory> &guide = {})
        : session(create_session(watched_park(), {.place = {-9, 0}}, guide)), touch{*session, {}} {
        touch.camera.viewport = viewport;
        touch.frames();
    }
    void tap(kinetra::Key key) {
        touch.input.tap(key);
        touch.frames();
    }
    void press(std::initializer_list<kinetra::Key> keys) {
        for (const kinetra::Key key : keys)
            touch.input.press(key);
        touch.frames(2);
        for (const kinetra::Key key : keys)
            touch.input.release(key);
        touch.frames(2);
    }
    void press(kinetra::Vec2 at, bool by_finger) {
        if (by_finger)
            touch.input.touch_tap(5, at);
        else
            touch.input.move_to(at).click();
        touch.frames();
    }
    bool watching() const { return session->watch() != nullptr; }

    std::unique_ptr<RideSession> session;
    kinetra_lab::testing::TouchSession touch;
};

inline float room_around(const kinetra::SolidScene &scene, kinetra::Vec3 place) {
    const auto near = scene.nearest(place, 1);
    return near ? near->surface.distance : 1.f;
}

inline WatchControls any_controls(std::mt19937 &random) {
    const auto signed_unit = [&random] { return kinetra::uniform_signed_unit(random); };
    WatchControls controls;
    switch (kinetra::uniform_index(random, 5)) {
    case 0:
        controls.move.y = 1;
        controls.look.x = signed_unit();
        break;
    case 1:
        controls.move.x = signed_unit();
        controls.move.y = signed_unit();
        break;
    case 2:
        controls.drag.x = 40 * signed_unit();
        controls.drag.y = 40 * signed_unit();
        break;
    case 3:
        controls.zoom = 3 * signed_unit();
        break;
    default:
        controls.look.y = signed_unit();
        controls.zoom_held = signed_unit();
        break;
    }
    return controls;
}

struct Flight {
    float closest{1};
    int frames{}, near{};

    void fly(const Park &park, std::uint32_t seed, int seconds) {
        constexpr int rate = 60, frames_each = 40;
        const auto place = park_scene(park);
        Crowd crowd(park, 4, seed);
        WatchCamera camera(park, place);
        std::mt19937 random(seed);
        WatchControls controls;
        std::size_t chosen = 0;
        for (int frame = 0; frame < seconds * rate; ++frame) {
            if (frame % frames_each == 0) {
                controls = any_controls(random);
                if (kinetra::uniform_index(random, 12) == 0)
                    camera.show(static_cast<WatchView>(kinetra::uniform_index(random, 3)));
                if (crowd.count() > 0 && kinetra::uniform_index(random, 8) == 0) {
                    chosen = (chosen + 1) % crowd.count();
                    camera.film_another(crowd.seen(1).at(chosen).filmed(), false);
                }
            }
            crowd.step();
            crowd.step();
            const auto filmed =
                crowd.count() > 0 ? std::optional{crowd.seen(1).at(chosen).filmed()} : std::nullopt;
            camera.advance(filmed, controls, 1.0 / rate, false, desktop);
            const float room = room_around(place.scene, camera.view().place);
            closest = std::min(closest, room);
            near += room < 0.5f;
            ++frames;
        }
    }
};

}
