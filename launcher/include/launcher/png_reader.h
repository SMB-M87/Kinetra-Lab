#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace launcher {
struct DecodedPng {
    int width{};
    int height{};
    std::vector<std::uint8_t> rgba{};
};

DecodedPng read_png(std::span<const std::uint8_t> bytes);
}
