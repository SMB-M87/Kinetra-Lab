#include "dotio/presentation/settings_file.h"

#include "dotio/difficulty.h"
#include "dotio/presentation/session.h"

#include "kinetra_lab/saved_settings.h"

#include <array>
#include <exception>
#include <stdexcept>
#include <string>

namespace dotio {
namespace {

constexpr std::array<const char *, difficulty_count> difficulty_keys{"easy", "medium", "hard", "legendary"};
static_assert(difficulty_keys.size() == difficulty_presets.size());

struct Loaded {
    std::optional<std::size_t> difficulty;
    bool unreadable{};
};

Loaded load(kinetra_lab::Store &store) {
    const auto result = settings_format().read(store, settings_entry, nlohmann::json::object());
    if (result.status == kinetra_lab::Document::Read::unreadable)
        return {std::nullopt, true};
    try {
        if (!result.data.is_object())
            throw std::invalid_argument("Dotio's settings are an object");
        const auto found = result.data.find("difficulty");
        if (found == result.data.end())
            return {};
        if (!found->is_string())
            throw std::invalid_argument("Dotio's saved difficulty is easy, medium, hard or legendary");
        return {difficulty_index(found->get<std::string>()), false};
    } catch (const std::exception &) {
        (void)kinetra_lab::Document::set_aside(store, settings_entry);
        return {std::nullopt, true};
    }
}

}

const kinetra_lab::Document &settings_format() {
    static const kinetra_lab::Document format("dotio.settings");
    return format;
}

std::optional<std::size_t> saved_difficulty(kinetra_lab::Store &store, kinetra_lab::SavedSet which) {
    if (!which.has(kinetra_lab::SavedSetting::dotio_difficulty))
        return std::nullopt;
    return load(store).difficulty;
}

bool save_difficulty(kinetra_lab::Store &store, std::size_t difficulty, kinetra_lab::SavedSet which) {
    if (difficulty >= difficulty_keys.size())
        throw std::invalid_argument("Unsupported Dotio difficulty");
    if (!which.has(kinetra_lab::SavedSetting::dotio_difficulty))
        return false;
    const auto loaded = load(store);
    if (loaded.difficulty == difficulty)
        return false;
    if (loaded.unreadable && store.read(settings_entry))
        return false;
    return settings_format().write(store, settings_entry, {{"difficulty", difficulty_keys[difficulty]}});
}

}
