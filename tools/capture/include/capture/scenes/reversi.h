#pragma once
#include "capture/scenes/scenes.h"

#include <cstddef>
#include <vector>

namespace capture {
class Stage;

void play_reversi_until(Stage &stage, std::size_t moves);
std::vector<Scene> reversi_scenes();
}
