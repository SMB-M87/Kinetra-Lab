#pragma once

#include <charconv>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace kinetra_lab {

template <typename Number>
Number number_argument(std::string_view text, const std::string &message,
                       Number minimum = std::numeric_limits<Number>::lowest(),
                       Number maximum = std::numeric_limits<Number>::max()) {
    Number result{};
    const char *const end = text.data() + text.size();
    const auto [parsed, error] = std::from_chars(text.data(), end, result);
    if (parsed != end || error != std::errc{} || result < minimum || result > maximum)
        throw std::invalid_argument(message);
    return result;
}

}
