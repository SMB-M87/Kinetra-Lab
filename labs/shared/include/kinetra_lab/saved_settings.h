#pragma once

#include "kinetra_lab/storage.h"

#include <kinetra/view/view_mode.h>
#include <nlohmann/json.hpp>

#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>

namespace kinetra_lab {

enum class SavedSetting {
    calm_mode,
    sound,
    dotio_difficulty,
    dotio_hud,
    dotio_ghost,
    view,
};

class SavedSet {
  public:
    constexpr SavedSet() = default;
    constexpr SavedSet(std::initializer_list<SavedSetting> settings) {
        for (const auto setting : settings)
            bits_ |= bit(setting);
    }
    [[nodiscard]] constexpr bool has(SavedSetting setting) const { return (bits_ & bit(setting)) != 0; }
    [[nodiscard]] constexpr SavedSet without(SavedSetting setting) const {
        SavedSet result = *this;
        result.bits_ &= ~bit(setting);
        return result;
    }

    constexpr bool operator==(const SavedSet &) const = default;

  private:
    static constexpr unsigned bit(SavedSetting setting) { return 1U << static_cast<unsigned>(setting); }
    unsigned bits_{};
};

inline constexpr SavedSet saved_settings{SavedSetting::calm_mode,        SavedSetting::sound,
                                         SavedSetting::dotio_difficulty, SavedSetting::dotio_hud,
                                         SavedSetting::dotio_ghost,      SavedSetting::view};

constexpr bool saved(SavedSetting setting) {
    return saved_settings.has(setting);
}

inline constexpr std::string_view settings_entry = "settings.json";

using LabViews = std::map<std::string, kinetra::ViewMode, std::less<>>;

struct Settings {
    bool calm{};
    bool sound_on{};
    float volume{};
    LabViews views{};

    bool operator==(const Settings &) const = default;
};

[[nodiscard]] const Document &settings_format();

[[nodiscard]] nlohmann::json settings_data(const Settings &settings, SavedSet which = saved_settings);

[[nodiscard]] Settings settings_from(const nlohmann::json &data, Settings fallback,
                                     SavedSet which = saved_settings);

struct LoadedSettings {
    Settings settings;
    Document::Read status{Document::Read::fresh};
};

[[nodiscard]] LoadedSettings load_settings(Store &store, const Settings &fallback,
                                           SavedSet which = saved_settings);

bool save_settings(Store &store, const Settings &settings, SavedSet which = saved_settings);

}
