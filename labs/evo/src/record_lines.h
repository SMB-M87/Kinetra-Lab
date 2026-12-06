#pragma once
// The lines of the lab's text records, a stored generation (archive.cpp) and a school's
// record (graduates.cpp): a key word and its values, read strictly. `kind` names the record
// in the message of a refusal.
#include <charconv>
#include <cstdint>
#include <istream>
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
