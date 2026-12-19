#pragma once

#include <kinetra/view/color_vision.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace capture {
void write_png(const std::filesystem::path &path, std::uint32_t width, std::uint32_t height,
               std::span<const std::uint8_t> rgb);

void simulate_vision(std::span<std::uint8_t> rgb, kinetra::ColorVision vision);
}
