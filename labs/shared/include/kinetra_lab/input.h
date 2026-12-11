#pragma once

#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

/// The actions shared by the Lab applications, over Kinetra's action layer (view/actions.h).
/// Headless: it uses only Kinetra's input types, so the rule is testable without a window. The
/// input mechanisms are Kinetra's: kinetra::without_keys (view/input.h) and kinetra::ModalPause
/// (view/modal_pause.h).
namespace kinetra_lab {

/// The actions every lab shares. None yet beyond those Kinetra defines (move, point, pan, zoom
/// and its overlay actions): an action every lab needs goes here, before `count`, with its keys
/// in bindings(). SMB-M87/Kinetra-Lab#728 adds pause, step and slow motion.
enum class LabAction { count };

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
        // The shared actions bind their keys here: result[LabAction::...] = {{{Key::...}}, {}};
        return result;
    }();
    return lab;
}

/// The actions of the frame `input`, through bindings(); `previous` is the frame before's, for
/// the pan and the last device (kinetra::read_actions()).
inline Actions actions(const kinetra::Input &input, const Actions &previous = {}) {
    return kinetra::read_actions(input, bindings(), previous);
}

/// Movement direction, the `move` action of bindings(): x is right minus left, y is up minus
/// down (world axes, Y up). Opposite keys cancel; diagonals are not normalized.
inline kinetra::Vec2 direction(const kinetra::Input &input) {
    return kinetra::read_direction(input, bindings().move);
}

} // namespace kinetra_lab
