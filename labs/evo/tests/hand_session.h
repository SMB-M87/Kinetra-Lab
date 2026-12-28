#pragma once

#include "evo/presentation/session.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <cstdint>
#include <string_view>

namespace evo::testing {

inline void wake_touch(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                       kinetra::Vec2 at) {
    const auto stands = camera.position;
    input.touch_down(1, at);
    kinetra_lab::testing::run(session, input, camera, 1);
    input.touch_move(1, at + kinetra::Vec2{40, 0});
    kinetra_lab::testing::run(session, input, camera, 1);
    input.touch_up(1);
    kinetra_lab::testing::run(session, input, camera, 1);
    camera.position = stands;
    kinetra_lab::testing::run(session, input, camera, 2);
}

inline void hold(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                 std::int64_t finger, kinetra::Vec2 at) {
    input.touch_down(finger, at);
    for (int frame = 0; frame < 6; ++frame)
        session.advance(0.1, input.next_frame(), camera);
    input.touch_up(finger);
    kinetra_lab::testing::run(session, input, camera, 2);
}

inline void open_hand(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                      kinetra::Vec2 at) {
    if (session.device() == kinetra::Device::touch) {
        hold(session, input, camera, 71, at);
        return;
    }
    input.move_to(at).click(kinetra::MouseButton::right);
    kinetra_lab::testing::run(session, input, camera, 1);
}

inline bool hand_open(const Session &session) {
    return kinetra_lab::testing::rect_of(session, "evo.hand.menu").has_value();
}

inline void close_hand(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera) {
    const auto stands = camera.position;
    camera.position += kinetra::Vec2{1e5f, 0};
    kinetra_lab::testing::run(session, input, camera, 1);
    REQUIRE_FALSE(hand_open(session));
    camera.position = stands;
    kinetra_lab::testing::run(session, input, camera, 1);
}

inline void press_line(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                       std::string_view card) {
    INFO(card);
    const auto line = kinetra_lab::testing::rect_of(session, card);
    REQUIRE(line.has_value());
    if (session.device() == kinetra::Device::touch)
        input.touch_tap(72, line->center());
    else
        input.move_to(line->center()).click();
    kinetra_lab::testing::run(session, input, camera, 2);
}

inline void use_hand(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                     kinetra::Vec2 at, std::string_view card) {
    open_hand(session, input, camera, at);
    press_line(session, input, camera, card);
    if (session.device() == kinetra::Device::touch && card != "evo.hand.food")
        press_line(session, input, camera, card);
}

}
