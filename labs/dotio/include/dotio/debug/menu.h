#pragma once

#include <kinetra/view/debug_menu.h>

#include <vector>

namespace dotio {
class Application;

/// The rows of Dotio's debug menu for `application`, as Application::debug_entries() describes
/// them: the sections SIMULATION, LAYERS, ENEMIES, SPAWNING and SYSTEMS, then ZOOM, GHOST
/// CAMERA and RESET PARAMETERS. The rows refer to `application`, which must outlive them.
std::vector<kinetra::DebugEntry> debug_menu(Application &application);
} // namespace dotio
