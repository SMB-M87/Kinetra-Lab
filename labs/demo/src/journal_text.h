#pragma once
// The recipe of a scene file's scene in Demo's journal (Application::store()). Private to the
// Demo's sources.

#include "demo/world/scene_layout.h"

#include <cstdint>
#include <string>

namespace demo {

/// The recipe lines of a scene of `layout` for `seed`, shown as `name`: `layout`, the seed and
/// the name, then every wall, home and script of the layout, every number exact.
std::string layout_recipe(std::uint32_t seed, const std::string &name, const SceneLayout &layout);

} // namespace demo
