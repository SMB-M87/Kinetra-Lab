#pragma once

#include "kinetra_lab/arguments.h"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace dotio {

inline std::pair<std::uint64_t, std::uint64_t> seed_range(std::string_view text) {
    const auto dash = text.find('-');
    const auto first = text.substr(0, dash);
    const auto last = dash == std::string_view::npos ? first : text.substr(dash + 1);
    const auto message = "Invalid seeds: " + std::string(text);
    const auto from = kinetra_lab::number_argument<std::uint64_t>(first, message);
    const auto to = kinetra_lab::number_argument<std::uint64_t>(
        last, message, 0, std::numeric_limits<std::uint64_t>::max() - 1);
    if (to < from || to - from >= 100000)
        throw std::invalid_argument(message);
    return {from, to};
}

}
