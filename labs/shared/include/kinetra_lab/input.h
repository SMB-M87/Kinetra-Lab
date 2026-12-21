#pragma once

#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>
#include <kinetra/view/time_control.h>

#include <array>

namespace kinetra_lab {

enum class LabAction { pause, step, slow_motion, count };

using Bindings = kinetra::Bindings<LabAction>;
using Actions = kinetra::Actions<LabAction>;

inline const Bindings &bindings() {
    static const Bindings lab = [] {
        using kinetra::Key;
        Bindings result;
        result.move = {.up = {{{Key::w}, {Key::up}}, {}},
                       .down = {{{Key::s}, {Key::down}}, {}},
                       .left = {{{Key::a}, {Key::left}}, {}},
                       .right = {{{Key::d}, {Key::right}}, {}}};
        result[LabAction::pause] = {{{Key::space}}, {}};
        result[LabAction::step] = {{{Key::t}}, {}};
        result[LabAction::slow_motion] = {{{Key::v}}, {}};
        return result;
    }();
    return lab;
}

inline Actions actions(const kinetra::Input &input, const Actions &previous = {}) {
    return kinetra::read_actions(input, bindings(), previous);
}

inline void apply_time_actions(const Actions &actions, kinetra::TimeControl &time) {
    if (actions[LabAction::pause].started)
        time.toggle_pause();
    if (actions[LabAction::step].started)
        time.request_step();
    if (actions[LabAction::slow_motion].started)
        time.cycle_speed();
}

inline void read_time_keys(const kinetra::Input &input, kinetra::TimeControl &time, bool debug) {
    if (debug)
        apply_time_actions(actions(input), time);
}

inline constexpr std::array<kinetra::Key, 14> steering_keys{
    kinetra::Key::w,        kinetra::Key::a,        kinetra::Key::s,      kinetra::Key::d,
    kinetra::Key::up,       kinetra::Key::down,     kinetra::Key::left,   kinetra::Key::right,
    kinetra::Key::pad_a,    kinetra::Key::pad_b,    kinetra::Key::pad_up, kinetra::Key::pad_down,
    kinetra::Key::pad_left, kinetra::Key::pad_right};

inline kinetra::Input pointer_only(const kinetra::Input &input) {
    return kinetra::without_keys(input, steering_keys);
}

inline kinetra::Vec2 direction(const kinetra::Input &input) {
    return kinetra::read_direction(input, bindings().move);
}

}
