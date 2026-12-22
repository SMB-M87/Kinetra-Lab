#pragma once
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace evo::random_state {

std::string text_of(const std::mt19937 &engine);
std::optional<std::mt19937> engine_of(std::string_view text);

}
