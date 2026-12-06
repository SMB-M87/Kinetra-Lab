#include "random_state.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace evo::random_state {
namespace {
constexpr std::size_t n = std::mt19937::state_size, m = std::mt19937::shift_size;
constexpr std::uint32_t upper = 0x80000000u, lower = 0x7fffffffu;
constexpr auto matrix = static_cast<std::uint32_t>(std::mt19937::xor_mask);

/// The numbers of `text`, or empty when anything else is in it.
std::optional<std::vector<std::uint32_t>> numbers_of(std::string_view text) {
    std::vector<std::uint32_t> numbers;
    const char *at = text.data(), *const end = text.data() + text.size();
    while (true) {
        while (at != end && *at == ' ')
            ++at;
        if (at == end)
            return numbers;
        std::uint32_t number{};
        const auto [next, error] = std::from_chars(at, end, number);
        if (error != std::errc{} || (next != end && *next != ' '))
            return std::nullopt;
        numbers.push_back(number);
        at = next;
    }
}

/// The word y of a twist, (a & upper) | (b & lower), from what the twist added: y >> 1, with
/// the matrix where y was odd. The matrix's top bit tells, as y >> 1 never has it.
std::uint32_t untwisted(std::uint32_t added) {
    const bool odd = (added & upper) != 0;
    return ((odd ? added ^ matrix : added) << 1U) | (odd ? 1U : 0U);
}

/// The standard's words from libstdc++'s batch `batch` at `position`. The batch holds words
/// that replaced the ones before it; those the standard still counts are found by undoing
/// the twist, as each new word holds an old word's top bit and the next one's other bits.
Words standard_of(const Words &batch, std::size_t position) {
    if (position >= n)
        return batch;
    Words old{};
    const auto take = [&](std::size_t k, std::uint32_t added) {
        const auto y = untwisted(added);
        old[k] |= y & upper;
        if (k + 1 < n)
            old[k + 1] |= y & lower;
    };
    // The batch's word k is old[k + m], or for the last m words batch[k + m - n], with the
    // twist of old[k] and old[k + 1] added; the latter are found first.
    for (std::size_t k = n - m; k < n; ++k)
        take(k, batch[k] ^ batch[k + m - n]);
    for (std::size_t k = 0; k < n - m; ++k)
        take(k, batch[k] ^ old[k + m]);
    // The words the batch used up, after the old ones it has not yet passed. Only old[0]'s
    // top bit is known, and only that is ever used again.
    Words words{};
    std::size_t at = 0;
    for (std::size_t k = position; k < n; ++k)
        words[at++] = old[k];
    for (std::size_t k = 0; k < position; ++k)
        words[at++] = batch[k];
    return words;
}

/// Whether this library writes an engine as libstdc++ does, with its position after it.
bool writes_position() {
    std::ostringstream text;
    text << std::mt19937{};
    const auto numbers = numbers_of(text.str());
    return numbers && numbers->size() == n + 1;
}
} // namespace

Words words_of(const std::mt19937 &engine) {
    std::ostringstream text;
    text << engine;
    const auto numbers = numbers_of(text.str());
    if (!numbers || (numbers->size() != n && numbers->size() != n + 1))
        throw std::logic_error("This standard library writes a std::mt19937 in a form Evo does not know");
    Words words{};
    std::copy_n(numbers->begin(), n, words.begin());
    return numbers->size() == n ? words : standard_of(words, numbers->back());
}

std::string text_of(const std::mt19937 &engine) {
    std::string text;
    for (const auto word : words_of(engine)) {
        if (!text.empty())
            text += ' ';
        text += std::to_string(word);
    }
    return text;
}

std::optional<std::mt19937> engine_of(std::string_view text) {
    const auto numbers = numbers_of(text);
    if (!numbers || (numbers->size() != n && numbers->size() != n + 1))
        return std::nullopt;
    Words words{};
    std::copy_n(numbers->begin(), n, words.begin());
    if (numbers->size() == n + 1) {
        if (numbers->back() > n)
            return std::nullopt;
        words = standard_of(words, numbers->back());
    }
    // The standard's words, with the position libstdc++ reads after them: a batch used up.
    std::ostringstream standard;
    for (std::size_t k = 0; k < n; ++k)
        standard << (k == 0 ? "" : " ") << words[k];
    if (writes_position())
        standard << ' ' << n;
    std::mt19937 engine;
    std::istringstream in(standard.str());
    if (!(in >> engine))
        return std::nullopt;
    return engine;
}

} // namespace evo::random_state
