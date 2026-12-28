#pragma once

#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/actions.h>

namespace evo {

enum class PlayAction { next_cluster, cinema, count };
using PlayActions = kinetra::Actions<PlayAction>;
using HandControls = kinetra::ui::TouchControls<PlayAction>;

}
