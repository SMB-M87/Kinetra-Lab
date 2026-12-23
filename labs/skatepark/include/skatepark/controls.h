#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

namespace skatepark {

enum class RideAction { pop, trick, camera, restart, pause, build, watch, count };

using Bindings = kinetra::Bindings<RideAction>;
using Actions = kinetra::Actions<RideAction>;

struct RideControls {
    kinetra::Vec2 direction{};
    bool pop{};
    bool trick{};
    bool restart{};
    friend bool operator==(const RideControls &, const RideControls &) = default;
};

inline const Bindings &bindings() {
    static const Bindings ride = [] {
        using kinetra::Key;
        Bindings result;
        result.move = {.up = {{{Key::w}, {Key::up}, {Key::pad_up}}, {}},
                       .down = {{{Key::s}, {Key::down}, {Key::pad_down}}, {}},
                       .left = {{{Key::a}, {Key::left}, {Key::pad_left}}, {}},
                       .right = {{{Key::d}, {Key::right}, {Key::pad_right}}, {}}};
        result[RideAction::pop] = {{{Key::space}, {Key::pad_a}}, {}};
        result[RideAction::trick] = {{{Key::f}, {Key::pad_b}}, {}};
        result[RideAction::camera] = {{{Key::c}}, {}};
        result[RideAction::restart] = {{{Key::r}}, {}};
        result[RideAction::pause] = {{{Key::p}}, {}};
        result[RideAction::build] = {{{Key::b}, {Key::pad_down, Key::pad_a, Key::pad_b}}, {}};
        result[RideAction::watch] = {{{Key::v}, {Key::pad_up, Key::pad_a, Key::pad_b}}, {}};
        return result;
    }();
    return ride;
}

inline RideControls ride_controls(const Actions &actions) {
    return {.direction = actions.move,
            .pop = actions[RideAction::pop].held || actions[RideAction::pop].started,
            .trick = actions[RideAction::trick].held || actions[RideAction::trick].started,
            .restart = actions[RideAction::restart].started};
}

}
