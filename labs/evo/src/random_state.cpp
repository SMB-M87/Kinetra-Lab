#include "random_state.h"

#include <kinetra/simulation/random.h>

#include <charconv>
#include <cstddef>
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
    for (auto &word : words) {
        if (&word != &words.front()) {
            if (!text.starts_with(' '))
                return std::nullopt;
            text.remove_prefix(1);
        }
        const auto [next, error] = std::from_chars(text.data(), text.data() + text.size(), word);
        if (error != std::errc{})
            return std::nullopt;
        text.remove_prefix(static_cast<std::size_t>(next - text.data()));
    }
    return text.empty() ? kinetra::engine_after(words) : std::nullopt;
}

}
