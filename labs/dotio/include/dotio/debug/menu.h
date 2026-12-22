#pragma once

#include "dotio/debug/layers.h"

#include <kinetra/view/debug_menu.h>

#include <vector>

namespace dotio {
class Application;

std::vector<kinetra::DebugEntry> debug_menu(Application &application);
void add_layer_entries(Layers &layers, std::vector<kinetra::DebugEntry> &entries);
void add_layer_entries(Layers &layers, Layer &open, std::vector<kinetra::DebugEntry> &entries);
}
