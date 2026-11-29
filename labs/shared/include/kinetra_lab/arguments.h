#pragma once

#include <charconv>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

/// Numbers from the command line, read the same way by every Lab executable. Headless and
/// without Kinetra: only the standard library.
namespace kinetra_lab {

/// The whole of `text` as a `Number` in [`minimum`, `maximum`], read without a locale.
///
/// Stricter than std::stoi and std::stoull: no space or plus sign before the number, nothing
/// after it, no minus sign for an unsigned type, and a value the type cannot hold is refused
/// instead of wrapped. Throws std::invalid_argument(`message`) for every other text, so a
/// program reports its own words for whatever was typed.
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

} // namespace kinetra_lab
