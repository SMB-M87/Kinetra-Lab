#pragma once

#include "launcher/applications.h"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace capture {
inline constexpr int still_width = 480, still_height = 270;

struct StillCard {
    std::string name;
    launcher::Variant variant;
    std::size_t configuration;
};

std::vector<StillCard> still_cards();

void write_stills(const std::filesystem::path &directory, std::span<const std::string> names);
}
