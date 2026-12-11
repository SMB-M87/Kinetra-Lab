#include "demo/input/mapping.h"

#include "kinetra_lab/input.h"

namespace demo {
const kinetra::Bindings<Action> &bindings() {
    static const kinetra::Bindings<Action> demo = [] {
        using kinetra::Key;
        kinetra::Bindings<Action> result;
        result.move = kinetra_lab::bindings().move;
        result[Action::turn_left] = {{{Key::q}, {Key::shift, Key::left}}, {}};
        result[Action::turn_right] = {{{Key::e}, {Key::shift, Key::right}}, {}};
        result[Action::strafe_left] = {{{Key::a}}, {}};
        result[Action::strafe_right] = {{{Key::d}}, {}};
        result[Action::shift] = {{{Key::shift}}, {}};
        return result;
    }();
    return demo;
}

FrameCommands read_commands(const Actions &actions) {
    FrameCommands commands;
    commands.player.direction = actions.move;
    commands.player.turn_left = actions[Action::turn_left].held;
    commands.player.turn_right = actions[Action::turn_right].held;
    const bool shift = actions[Action::shift].held;
    // Shift turns the arrows into rotation, so only A and D still move sideways.
    if (shift)
        commands.player.direction.x =
            float(actions[Action::strafe_right].held) - float(actions[Action::strafe_left].held);
    commands.camera_pan = commands.player.direction;
    // A default: the session's DebugChoices::apply() replaces it with what Debug Mode allows.
    commands.zoom_steps = actions.zoom;

    if (actions.point.started)
        commands.pointer =
            PointerCommand{shift ? PointerAction::walk_player : PointerAction::walk, actions.point.position};
    return commands;
}

FrameCommands read_commands(const kinetra::Input &input) {
    return read_commands(kinetra::read_actions(input, bindings()));
}
} // namespace demo
