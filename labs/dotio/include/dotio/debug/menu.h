#pragma once

#include <kinetra/view/debug_menu.h>

#include <vector>

namespace dotio {
class Application;

std::vector<kinetra::DebugEntry> debug_menu(Application &application);
}
