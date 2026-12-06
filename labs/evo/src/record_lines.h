#pragma once
// The lines of the lab's text records, a stored generation (archive.cpp), a school's record
// (graduates.cpp) and a stored world (world_state.cpp): a key word and its values, read
// strictly, and floats as the digits of their bits. `kind` names the record in the message
// of a refusal.
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace evo::record {

[[noreturn]] inline void refuse(std::string_view kind, const std::string &what) {
    throw std::runtime_error("Invalid " + std::string(kind) + ": " + what);
}

/// The next word of `line` as a whole number of at most `most`.
inline std::uint64_t number(std::istringstream &line, std::string_view kind, const std::string &what,
                            std::uint64_t most) {
    std::string word;
    line >> word;
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size() || value > most)
        refuse(kind, what + " is missing or out of range");
    return value;
}

/// Writes `value` as the eight hexadecimal digits of its bits, so it reads back bit for bit
/// on every platform.
inline void put_float(std::ostream &out, float value) {
    constexpr std::string_view digits = "0123456789abcdef";
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (int shift = 28; shift >= 0; shift -= 4)
        out.put(digits[(bits >> shift) & 0xf]);
}

/// The float put_float() wrote as `text`; refuses other text and a value that is not finite.
inline float float_of(std::string_view text, std::string_view kind, const std::string &what) {
    std::uint32_t bits = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), bits, 16);
    if (text.size() != 8 || error != std::errc{} || end != text.data() + text.size())
        refuse(kind, what + " is not eight hexadecimal digits");
    const float value = std::bit_cast<float>(bits);
    if (!std::isfinite(value))
        refuse(kind, what + " is not finite");
    return value;
}

/// The next line of `in`, which must start with the word `key`, without that word.
inline std::istringstream keyed_line(std::istream &in, std::string_view kind, std::string_view key) {
    std::string text, word;
    if (!std::getline(in, text))
        refuse(kind, "the line '" + std::string(key) + "' is missing");
    std::istringstream line(text);
    line >> word;
    if (word != key)
        refuse(kind, "expected '" + std::string(key) + "' and found '" + word + "'");
    return line;
}

} // namespace evo::record
