#pragma once

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace kinetra_lab::testing {

struct TouchSession {
    Session &session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input{};
    double step = 1.0 / 60;

    void frames(int count = 3) {
        for (int i = 0; i < count; ++i)
            session.advance(step, input.next_frame(), camera);
    }
    bool shows(std::string_view card) const {
        return std::ranges::any_of(
            session.explained().entries(),
            [card](const kinetra::ui::ExplainEntry &entry) { return entry.card == card; });
    }
    void show_controls() {
        input.touch_tap(90, {camera.viewport.x / 2, camera.viewport.y / 3});
        frames();
    }
    void tap_help() {
        input.touch_tap(91, Guide::help_rect().center());
        frames();
    }
};

template <typename A>
std::vector<kinetra::ui::Rect> shown_areas(kinetra::ui::TouchControls<A> controls, kinetra::Vec2 viewport) {
    kinetra::SyntheticInput fingers;
    fingers.touch_tap(90, {viewport.x / 2, viewport.y / 3});
    const kinetra::Bindings<A> bindings{};
    kinetra::Actions<A> actions{};
    actions = controls.read(fingers.next_frame(), bindings, actions, viewport);
    controls.read(fingers.next_frame(), bindings, actions, viewport);
    return controls.areas(kinetra::ui::default_theme());
}

struct MenuDigit {
    bool shown_with_finger{}, shown_after_digit{};
};

inline MenuDigit type_digit_on_debug_row(TouchSession &touch, std::string_view control,
                                         std::string_view row = "UPS") {
    touch.input.tap(kinetra::Key::shift).tap(kinetra::Key::control);
    touch.frames();
    touch.show_controls();
    touch.input.touch_down(1, debug_row_point(touch.camera.viewport, touch.session.debug_rows(), row));
    touch.frames();
    MenuDigit seen;
    seen.shown_with_finger = touch.shows(control);
    touch.input.type("3");
    touch.frames(1);
    seen.shown_after_digit = touch.shows(control);
    touch.input.touch_up(1);
    return seen;
}

inline bool covers(kinetra::ui::Rect a, kinetra::ui::Rect b) {
    const float x = std::min(a.right(), b.right()) - std::max(a.left(), b.left());
    const float y = std::min(a.bottom(), b.bottom()) - std::max(a.top(), b.top());
    return x >= 1 && y >= 1;
}

inline std::optional<kinetra::ui::Rect> explain_card(const Session &session, kinetra::Vec2 pointer,
                                                     const kinetra::Camera2D &camera) {
    const auto &entries = session.explained().entries();
    if (entries.empty())
        return std::nullopt;
    const auto &card = entries.back();
    const auto *under = kinetra::ui::explained_at(session.explained(), pointer, camera);
    if (card.world || !under || under == &card || under->card != card.card || card.rect.contains(pointer))
        return std::nullopt;
    return card.rect;
}

struct CardSweep {
    int shown{};
    std::vector<kinetra::Vec2> covering{};
};

inline CardSweep sweep_explain_cards(TouchSession &touch, std::span<const kinetra::ui::Rect> controls,
                                     float spacing = 50) {
    const kinetra::Vec2 viewport = touch.camera.viewport;
    const auto clear_of = [&](kinetra::Vec2 point) {
        return point.y > kinetra::SettingsOverlay::toolbar_height &&
               std::ranges::none_of(controls,
                                    [point](const kinetra::ui::Rect &area) { return area.contains(point); });
    };
    CardSweep sweep;
    const std::int64_t finger = 92;
    bool down = false;
    for (float y = spacing / 2; y < viewport.y; y += spacing)
        for (float x = spacing / 2; x < viewport.x; x += spacing) {
            const kinetra::Vec2 point{x, y};
            if (!clear_of(point))
                continue;
            if (down)
                touch.input.touch_move(finger, point);
            else
                touch.input.touch_down(finger, point);
            down = true;
            touch.frames(30);
            const auto card = explain_card(touch.session, point, touch.camera);
            if (!card)
                continue;
            ++sweep.shown;
            if (std::ranges::any_of(controls,
                                    [&](const kinetra::ui::Rect &area) { return covers(*card, area); }))
                sweep.covering.push_back(point);
        }
    if (down)
        touch.input.touch_up(finger);
    touch.frames(1);
    return sweep;
}

}
