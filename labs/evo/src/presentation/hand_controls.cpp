#include "evo/presentation/hand_controls.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <utility>

namespace evo {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

ui::TouchControls<PlayAction> second_column() {
    return ui::TouchControls<PlayAction>{{ui::action_button(PlayAction::fire, "4"),
                                          ui::action_button(PlayAction::drought, "5"),
                                          ui::action_button(PlayAction::hunters, "6")}};
}

float nearest(std::span<const ui::TouchControlState> states, Vec2 at) {
    float best = std::numeric_limits<float>::max();
    for (const auto &state : states)
        if (const float away = kinetra::distance(at, state.center);
            away <= state.radius * ui::TouchStyle{}.reach)
            best = std::min(best, away);
    return best;
}
}

float HandControls::column_step(Vec2 viewport) {
    return (2 * ui::TouchStyle{}.button_radius + column_gap) * ui::touch_scale(viewport);
}

HandControls::HandControls()
    : TouchControls{{ui::action_button(PlayAction::food, "1", ui::TouchCorner::bottom_right),
                     ui::action_button(PlayAction::wood, "2", ui::TouchCorner::bottom_right),
                     ui::action_button(PlayAction::stone, "3", ui::TouchCorner::bottom_right),
                     ui::action_button(PlayAction::next_cluster, "G", ui::TouchCorner::bottom_left)}},
      second_(second_column()) {
}

void HandControls::set_lab(bool lab) {
    if (lab == lab_)
        return;
    lab_ = lab;
    for (const auto &state : second_.states())
        if (state.finger)
            resting_.push_back(*state.finger);
    second_ = second_column();
    second_fingers_.clear();
    lab_states_.clear();
}

kinetra::Input HandControls::without_resting(kinetra::Input input, const kinetra::Input &frame) {
    std::erase_if(resting_, [&](std::int64_t id) {
        const auto finger = std::ranges::find(frame.fingers, id, &kinetra::Finger::id);
        return finger == frame.fingers.end() || finger->started;
    });
    std::erase_if(input.fingers, [this](const kinetra::Finger &finger) {
        return std::ranges::find(resting_, finger.id) != resting_.end();
    });
    return input;
}

kinetra::Input HandControls::take_second(kinetra::Input &input, bool claims, float step) {
    std::erase_if(second_fingers_, [&](std::uint64_t went_down) {
        return std::ranges::find(input.fingers, went_down, &kinetra::Finger::went_down) ==
               input.fingers.end();
    });
    if (claims)
        for (const auto &finger : input.fingers)
            if (finger.started) {
                const float own = nearest(lab_states_, finger.start);
                if (own < std::numeric_limits<float>::max() && own < nearest(states(), finger.start))
                    second_fingers_.push_back(finger.went_down);
            }
    const auto second = [this](const kinetra::Finger &finger) {
        return std::ranges::find(second_fingers_, finger.went_down) != second_fingers_.end();
    };
    kinetra::Input theirs = input;
    std::erase_if(theirs.fingers, [&](const kinetra::Finger &finger) { return !second(finger); });
    for (auto &finger : theirs.fingers) {
        finger.start.x += step;
        finger.position.x += step;
        finger.previous.x += step;
    }
    std::erase_if(input.fingers, second);
    return theirs;
}

PlayActions HandControls::read(const kinetra::Input &input, const kinetra::Bindings<PlayAction> &bindings,
                               const PlayActions &previous, Vec2 viewport) {
    return read(input, bindings, previous, viewport, input);
}

PlayActions HandControls::read(const kinetra::Input &input, const kinetra::Bindings<PlayAction> &bindings,
                               const PlayActions &previous, Vec2 viewport, const kinetra::Input &frame) {
    scale_ = ui::touch_scale(viewport);
    auto rest = without_resting(input, frame);
    if (!lab_)
        return TouchControls::read(rest, bindings, previous, viewport, frame);
    const float step = column_step(viewport);
    const auto theirs = take_second(rest, previous.device == kinetra::Device::touch, step);
    auto actions = TouchControls::read(rest, bindings, previous, viewport, frame);
    const auto second = second_.read(theirs, {}, previous, viewport, frame);
    if (second.device == kinetra::Device::touch)
        actions.device = kinetra::Device::touch;
    for (const auto action : {PlayAction::fire, PlayAction::drought, PlayAction::hunters}) {
        auto &button = actions.app.at(static_cast<std::size_t>(action));
        button.held = button.held || second[action].held;
        button.started = button.started || second[action].started;
    }
    lab_states_.assign(second_.states().begin(), second_.states().end());
    for (auto &state : lab_states_) {
        state.center.x -= step;
        state.origin.x -= step;
    }
    return actions;
}

bool HandControls::holds(std::int64_t finger) const {
    return TouchControls::holds(finger) || second_.holds(finger) ||
           std::ranges::find(resting_, finger) != resting_.end();
}

std::vector<ui::Rect> HandControls::areas(const ui::Theme &theme) const {
    auto areas = TouchControls::areas(theme);
    if (shown())
        for (const auto &state : lab_states_) {
            const Vec2 half{state.radius, state.radius};
            areas.push_back({state.center - half, half * 2});
        }
    return areas;
}

void HandControls::draw(kinetra::Runtime &runtime, const ui::Theme &theme) const {
    if (!shown())
        return;
    if (!lab_) {
        TouchControls::draw(runtime, theme);
        return;
    }
    std::vector<ui::TouchControlState> all(states().begin(), states().end());
    all.insert(all.end(), lab_states_.begin(), lab_states_.end());
    for (std::size_t index = 0; index < all.size(); ++index)
        if (index != play_tool_count)
            all[index].label.clear();
    ui::draw_touch_controls(runtime, theme, all, scale_);
}

}
