#pragma once
#include "capture/scenes/scenes.h"

#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace i4sim {
class FactoryController;
}

namespace capture {
inline constexpr float driving_speed = 0.3f;

void apply_menu_clicks(i4sim::FactoryController &controller, std::span<const std::string_view> labels);

std::vector<int> driving_movers(const std::filesystem::path &blueprint, int steps);

int busiest_window_start(std::span<const int> activity, int window, int stride);
}
