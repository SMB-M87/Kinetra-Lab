#pragma once

#include "demo/input/commands.h"
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

namespace demo {

enum class Action { turn_left, turn_right, strafe_left, strafe_right, shift, count };
using Actions = kinetra::Actions<Action>;
const kinetra::Bindings<Action> &bindings();

FrameCommands read_commands(const Actions &actions);
FrameCommands read_commands(const kinetra::Input &input);

}
