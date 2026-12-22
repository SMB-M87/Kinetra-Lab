#include "random_state.h"

#include <kinetra/simulation/random.h>

#include <charconv>
#include <system_error>

namespace evo::random_state {

std::string text_of(const std::mt19937 &engine) {
    std::string text;
    for (const auto word : kinetra::last_words(engine)) {
        if (!text.empty())
            text += ' ';
        text += std::to_string(word);
    }
    return text;
}

std::optional<std::mt19937> engine_of(std::string_view text) {
    kinetra::EngineWords words{};
    const char *at = text.data(), *const end = at + text.size();
    for (auto &word : words) {
        if (&word != &words.front() && (at == end || *at++ != ' '))
            return std::nullopt;
        const auto [next, error] = std::from_chars(at, end, word);
        if (error != std::errc{})
            return std::nullopt;
        at = next;
    }
    return at == end ? kinetra::engine_after(words) : std::nullopt;
}

}
