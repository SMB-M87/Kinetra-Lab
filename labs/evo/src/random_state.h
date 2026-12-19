#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace evo::random_state {

using Words = std::array<std::uint32_t, std::mt19937::state_size>;

Words words_of(const std::mt19937 &engine);
std::string text_of(const std::mt19937 &engine);
std::optional<std::mt19937> engine_of(std::string_view text);

}
