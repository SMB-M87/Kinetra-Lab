#pragma once
// The state of a std::mt19937 as text that every standard library reads back.
//
// The C++ standard prescribes the engine's text as its last 624 words, oldest first; libc++
// writes that. libstdc++ writes the 624 words of its current batch and then its position in
// it, 625 numbers, which libc++ cannot read and which libstdc++ needs. These functions write
// the standard's form on both and read either form on both, so a stored world is the same
// file, and goes on the same way, whichever library wrote it or reads it.
#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace evo::random_state {

/// The words of the standard's text: the last 624 words of `engine`, oldest first.
using Words = std::array<std::uint32_t, std::mt19937::state_size>;

/// The standard's words of `engine`, whichever library holds it.
Words words_of(const std::mt19937 &engine);
/// The standard's text of `engine`: its words with a space between each.
std::string text_of(const std::mt19937 &engine);
/// The engine `text` describes: the standard's 624 words, or libstdc++'s 625 numbers. Empty
/// for anything else.
std::optional<std::mt19937> engine_of(std::string_view text);

} // namespace evo::random_state
