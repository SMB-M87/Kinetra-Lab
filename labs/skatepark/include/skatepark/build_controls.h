#pragma once

#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

namespace skatepark {

enum class BuildAction { place, turn, remove, undo, view, zoom, parks, ride, previous, next, bar, count };

using BuildBindings = kinetra::Bindings<BuildAction>;
using BuildActions = kinetra::Actions<BuildAction>;

inline const BuildBindings &build_bindings() {
    static const BuildBindings build = [] {
        using kinetra::Key;
        BuildBindings result;
        result.move = {.up = {{{Key::w}, {Key::up}, {Key::pad_up}}, {}},
                       .down = {{{Key::s}, {Key::down}, {Key::pad_down}}, {}},
                       .left = {{{Key::a}, {Key::left}, {Key::pad_left}}, {}},
                       .right = {{{Key::d}, {Key::right}, {Key::pad_right}}, {}}};
        result[BuildAction::place] = {{{Key::space}, {Key::enter}, {Key::pad_a}}, {}};
        result[BuildAction::turn] = {{{Key::r}, {Key::t}}, {}};
        result[BuildAction::remove] = {{{Key::backspace}, {Key::g}}, {}};
        result[BuildAction::undo] = {{{Key::u}}, {}};
        result[BuildAction::view] = {{{Key::c}}, {}};
        result[BuildAction::zoom] = {{{Key::v}}, {}};
        result[BuildAction::parks] = {{{Key::p}}, {}};
        result[BuildAction::ride] = {{{Key::b}}, {}};
        result[BuildAction::previous] = {{{Key::q}}, {}};
        result[BuildAction::next] = {{{Key::e}}, {}};
        result[BuildAction::bar] = {{{Key::tab}, {Key::pad_b}}, {}};
        return result;
    }();
    return build;
}

}
