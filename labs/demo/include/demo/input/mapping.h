#pragma once

#include "demo/input/commands.h"
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

namespace demo {

/// Demo's own actions, beyond the Lab's move.
enum class Action {
    /// Turn the player left or right while held: Q or E, or Shift with Left or Right, or the
    /// on-screen buttons on a touch screen.
    turn_left,
    turn_right,
    /// A and D, which still move the player sideways while Shift turns the arrows into turning.
    strafe_left,
    strafe_right,
    /// Shift: a click with it walks the player, and with it only A and D move sideways.
    shift,
    count
};
using Actions = kinetra::Actions<Action>;
/// Demo's bindings: the Lab's move (WASD or the arrow keys, kinetra_lab::bindings()) and the
/// keys of Action, written out so they do not follow Kinetra's defaults.
const kinetra::Bindings<Action> &bindings();

/// Adapt a frame's actions (read through bindings(), with the touch controls or without) to
/// application-owned commands: the move keys or stick move the player and the ghost camera,
/// the turn actions rotate, and the pointer's start (a left click or a tap) selects an agent
/// or sets a destination, or walks the player with Shift. The wheel's zoom is the session's
/// (DebugChoices::apply). The inspector's close button clears the selection.
FrameCommands read_commands(const Actions &actions);
/// The commands of `input` alone: read_commands() over its actions through bindings().
FrameCommands read_commands(const kinetra::Input &input);

} // namespace demo
