#pragma once
#include "capture/scenes/scenes.h"

#include "evo/scene_run.h"

#include <cstdint>
#include <vector>

namespace capture {

std::vector<Scene> style_scenes();

inline constexpr std::uint64_t catch_seconds = 600;
evo::World catch_world();
bool is_catch(const evo::ListedScene &listed);
}
