#include "skatepark/watch_controls.h"

#include <algorithm>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Key;
using kinetra::Vec2;

bool pushed(Vec2 direction) {
    return direction.x != 0 || direction.y != 0;
}

const kinetra::DirectionBinding &arrows() {
    static const kinetra::DirectionBinding keys{
        {{{Key::up}}, {}}, {{{Key::down}}, {}}, {{{Key::left}}, {}}, {{{Key::right}}, {}}};
    return keys;
}

}

bool WatchControls::idle() const {
    return !pushed(move) && !pushed(look) && !pushed(second) && !pushed(drag) && zoom == 0 &&
           zoom_held == 0 && !next && !camera;
}

const WatchBindings &watch_bindings() {
    static const WatchBindings watch = [] {
        WatchBindings result;
        result.move = {.up = {{{Key::w}, {Key::pad_up}}, {}},
                       .down = {{{Key::s}, {Key::pad_down}}, {}},
                       .left = {{{Key::a}, {Key::pad_left}}, {}},
                       .right = {{{Key::d}, {Key::pad_right}}, {}}};
        result.point = {};
        result.drag = {{}, {kinetra::MouseButton::left}};
        result[WatchAction::ride] = {{{Key::v}, {Key::pad_up, Key::pad_a, Key::pad_b}}, {}};
        result[WatchAction::next] = {{{Key::space}, {Key::pad_a}}, {}};
        result[WatchAction::camera] = {{{Key::c}}, {}};
        result[WatchAction::pause] = {{{Key::p}}, {}};
        result[WatchAction::second] = {{{Key::f}, {Key::pad_b}}, {}};
        result[WatchAction::nearer] = {{{Key::e}}, {}};
        result[WatchAction::farther] = {{{Key::q}}, {}};
        return result;
    }();
    return watch;
}

kinetra::Input BegunHere::only(kinetra::Input input) {
    for (std::size_t key = 0; key < keys_.size(); ++key) {
        keys_[key] = input.pressed[key] || (keys_[key] && input.held[key]);
        input.held[key] = input.held[key] && keys_[key];
    }
    std::vector<std::uint64_t> here;
    std::erase_if(input.fingers, [&](const kinetra::Finger &finger) {
        const bool begun = finger.started || std::ranges::count(fingers_, finger.went_down) > 0;
        if (begun)
            here.push_back(finger.went_down);
        return !begun;
    });
    fingers_ = std::move(here);
    return input;
}

WatchControls WatchHands::read(const WatchActions &actions, const kinetra::Input &input) {
    if (actions[WatchAction::ride].started) {
        held_ = false;
        return {.ride = true};
    }
    WatchControls controls{.look = kinetra::read_direction(input, arrows()),
                           .drag = actions.pan,
                           .zoom = actions.zoom,
                           .zoom_held = static_cast<float>(actions[WatchAction::nearer].held) -
                                        static_cast<float>(actions[WatchAction::farther].held),
                           .camera = actions[WatchAction::camera].started,
                           .pause = actions[WatchAction::pause].started};
    const bool next = actions[WatchAction::next].started;
    const auto &second = actions[WatchAction::second];
    if (second.started)
        used_ = false;
    if (second.held || second.started) {
        used_ = used_ || pushed(actions.move) || next;
        controls.second = actions.move;
        controls.pause = controls.pause || next;
    } else {
        controls.move = actions.move;
        controls.next = next;
    }
    const bool was_held = std::exchange(held_, second.held);
    const bool let_go = !second.held && (was_held || second.started);
    controls.camera = controls.camera || (let_go && !used_ && !input.focus_lost);
    return controls;
}

}
