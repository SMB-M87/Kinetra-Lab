#pragma once

#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>
#include <kinetra/view/time_control.h>

/// The actions shared by the Lab applications, over Kinetra's action layer (view/actions.h).
/// Headless: it uses only Kinetra's input types, so the rule is testable without a window. The
/// input mechanisms are Kinetra's: kinetra::without_keys (view/input.h) and kinetra::ModalPause
/// (view/modal_pause.h).
namespace kinetra_lab {

/// The actions every lab shares, beyond those Kinetra defines (move, point, pan, zoom and its
/// overlay actions): an action every lab needs goes here, before `count`, with its keys in
/// bindings(). The time actions act on the lab's kinetra::TimeControl (apply_time_actions()),
/// in debug mode only (read_time_keys()): they are debug controls, with no toolbar buttons
/// (SMB-M87/Kinetra-Lab#939).
enum class LabAction {
    /// Space: pauses a running simulation and resumes a paused one.
    pause,
    /// T: runs one tick and leaves the simulation paused.
    step,
    /// V: slow motion, the next speed of 1, 1/2, 1/4 and 1/8 and from 1/8 back to 1.
    slow_motion,
    count
};

/// The bindings and the frame's actions of a Lab application.
using Bindings = kinetra::Bindings<LabAction>;
using Actions = kinetra::Actions<LabAction>;

/// The Lab's bindings: move is WASD or the arrow keys, written out here so the Lab's keys do
/// not change with Kinetra's defaults; the pointer, pan and zoom are Kinetra's.
inline const Bindings &bindings() {
    static const Bindings lab = [] {
        using kinetra::Key;
        Bindings result;
        result.move = {.up = {{{Key::w}, {Key::up}}, {}},
                       .down = {{{Key::s}, {Key::down}}, {}},
                       .left = {{{Key::a}, {Key::left}}, {}},
                       .right = {{{Key::d}, {Key::right}}, {}}};
        // Keys the browser keeps (Escape, Tab, the F-keys) stay unbound: the web build has the
        // same keys as the desktop.
        result[LabAction::pause] = {{{Key::space}}, {}};
        result[LabAction::step] = {{{Key::t}}, {}};
        result[LabAction::slow_motion] = {{{Key::v}}, {}};
        return result;
    }();
    return lab;
}

/// The actions of the frame `input`, through bindings(); `previous` is the frame before's, for
/// the pan and the last device (kinetra::read_actions()).
inline Actions actions(const kinetra::Input &input, const Actions &previous = {}) {
    return kinetra::read_actions(input, bindings(), previous);
}

/// Applies the time actions that start in `actions` to `time`, in the order pause, step and
/// slow motion, so a step in the same frame as a pause still runs one tick.
inline void apply_time_actions(const Actions &actions, kinetra::TimeControl &time) {
    if (actions[LabAction::pause].started)
        time.toggle_pause();
    if (actions[LabAction::step].started)
        time.request_step();
    if (actions[LabAction::slow_motion].started)
        time.cycle_speed();
}

/// Applies the time keys of the frame `input` (bindings()) to `time` while `debug`, the lab's
/// debug mode, is on; with it off they change nothing. Pass the input the lab's own keys see:
/// none behind the open settings panel, none while the debug menu takes typed keys.
inline void read_time_keys(const kinetra::Input &input, kinetra::TimeControl &time, bool debug) {
    if (debug)
        apply_time_actions(actions(input), time);
}

/// Movement direction, the `move` action of bindings(): x is right minus left, y is up minus
/// down (world axes, Y up). Opposite keys cancel; diagonals are not normalized.
inline kinetra::Vec2 direction(const kinetra::Input &input) {
    return kinetra::read_direction(input, bindings().move);
}

} // namespace kinetra_lab
