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
    nlohmann::json data = nlohmann::json::object();
    std::optional<std::size_t> difficulty{};
    std::optional<bool> ghost{};
    bool unreadable{};
};

Loaded load(kinetra_lab::Store &store) {
    const auto result = settings_format().read(store, settings_entry, nlohmann::json::object());
    if (result.status == kinetra_lab::Document::Read::unreadable)
        return {.unreadable = true};
    try {
        if (!result.data.is_object())
            throw std::invalid_argument("Dotio's settings are an object");
        Loaded loaded{.data = result.data};
        if (const auto found = result.data.find("difficulty"); found != result.data.end()) {
            if (!found->is_string())
                throw std::invalid_argument("Dotio's saved difficulty is easy, medium, hard or legendary");
            loaded.difficulty = difficulty_index(found->get<std::string>());
        }
        if (const auto found = result.data.find("best_run_ghost"); found != result.data.end()) {
            if (!found->is_boolean())
                throw std::invalid_argument("Dotio's saved ghost is true or false");
            loaded.ghost = found->get<bool>();
        }
        return loaded;
    } catch (const std::exception &) {
        (void)kinetra_lab::Document::set_aside(store, settings_entry);
        return {.unreadable = true};
    }
}

bool save(kinetra_lab::Store &store, Loaded loaded, const char *key, const nlohmann::json &value) {
    if (loaded.unreadable && store.read(settings_entry))
        return false;
    loaded.data[key] = value;
    return settings_format().write(store, settings_entry, loaded.data);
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
    return save(store, loaded, "difficulty", difficulty_keys[difficulty]);
}

bool saved_ghost(kinetra_lab::Store &store, kinetra_lab::SavedSet which) {
    if (!which.has(kinetra_lab::SavedSetting::dotio_ghost))
        return ghost_by_default;
    return load(store).ghost.value_or(ghost_by_default);
}

bool save_ghost(kinetra_lab::Store &store, bool shown, kinetra_lab::SavedSet which) {
    if (!which.has(kinetra_lab::SavedSetting::dotio_ghost))
        return false;
    const auto loaded = load(store);
    if (loaded.ghost.value_or(ghost_by_default) == shown)
        return false;
    return save(store, loaded, "best_run_ghost", shown);
}

}
