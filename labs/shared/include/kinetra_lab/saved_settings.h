#pragma once

// The settings a run keeps between runs (SMB-M87/Kinetra-Lab#475, step 4): the one list that
// names them, and the run's settings file `settings.json` in the run's store. Headless: plain
// values and their JSON, no Kinetra types; the run's settings that the labs share
// (kinetra_lab::RunSettings in kinetra_lab/guide.h) fill and read them.

#include "kinetra_lab/storage.h"

#include <nlohmann/json.hpp>

#include <initializer_list>
#include <string_view>

namespace kinetra_lab {

/// A setting a run can keep between runs.
enum class SavedSetting {
    /// CALM MODE (kinetra::Accessibility::calm), which every lab of a run shares.
    calm_mode,
    /// SOUND: whether it plays and its volume (kinetra::SoundSettings), shared like CALM MODE.
    sound,
    /// Dotio's last difficulty, in Dotio's own file (dotio/presentation/settings_file.h).
    dotio_difficulty,
    /// Dotio's HUD places: the small map's and the bars' places, opacity and the map minimized,
    /// in Dotio's own file (dotio/presentation/hud_file.h).
    dotio_hud,
};

/// A set of SavedSetting values: which settings a run saves.
class SavedSet {
  public:
    constexpr SavedSet() = default;
    constexpr SavedSet(std::initializer_list<SavedSetting> settings) {
        for (const auto setting : settings)
            bits_ |= bit(setting);
    }
    /// Whether `setting` is in the set.
    [[nodiscard]] constexpr bool has(SavedSetting setting) const { return (bits_ & bit(setting)) != 0; }
    /// The set without `setting`, for a test that leaves one out.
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

/// The settings a run saves: the one switch point of decision O3 of SMB-M87/Kinetra-Lab#475.
/// A setting left out of this list is neither read nor written. Every function that reads or
/// writes a saved setting takes the set as a parameter with this list as its default, so a test
/// can leave each one out. Never saved, so a restart is a clean start for debugging: VSync,
/// STATISTICS, DEBUG MODE, FRAME TIMES, the debug menu's overlay rows and its cheats (Dotio's
/// INVULNERABLE).
inline constexpr SavedSet saved_settings{SavedSetting::calm_mode, SavedSetting::sound,
                                         SavedSetting::dotio_difficulty, SavedSetting::dotio_hud};

/// Whether `setting` is in saved_settings.
constexpr bool saved(SavedSetting setting) {
    return saved_settings.has(setting);
}

/// The entry of the run's shared settings in the run's store.
inline constexpr std::string_view settings_entry = "settings.json";

/// What the settings file holds. Its sound values have no defaults of their own: a reader
/// passes Kinetra's (RunSettings in kinetra_lab/guide.h), so the defaults live in one place.
struct Settings {
    /// CALM MODE.
    bool calm{};
    /// Whether sound plays.
    bool sound_on{};
    /// The master volume, 0 to 1.
    float volume{};

    bool operator==(const Settings &) const = default;
};

/// The format of the settings file: `kinetra-lab.settings`, version 1. A file written before
/// SMB-M87/Kinetra-Lab#938 may hold each lab's `guides` (its tour and hints): reading ignores
/// them, and the next write leaves them out.
[[nodiscard]] const Document &settings_format();

/// The data of the settings file for `settings`: only the settings in `which` (saved_settings),
/// so a setting left out of it is not written.
[[nodiscard]] nlohmann::json settings_data(const Settings &settings, SavedSet which = saved_settings);

/// `fallback` with what `data` holds of the settings in `which` (saved_settings); a setting the
/// data lacks, or one not in `which`, keeps the fallback's value, and a field it does not know
/// (an old file's `guides`) is ignored. Throws std::invalid_argument
/// when `data` is not an object or a value it holds has the wrong type or range (a volume
/// outside 0 to 1).
[[nodiscard]] Settings settings_from(const nlohmann::json &data, Settings fallback,
                                     SavedSet which = saved_settings);

/// The settings file's settings and what reading it found.
struct LoadedSettings {
    Settings settings;
    Document::Read status{Document::Read::fresh};
};

/// The settings in `store`'s settings file, or `fallback`: with no file, a file of a newer
/// build, or one that does not read or decode, which is then set aside
/// (Document::set_aside), so the next write starts afresh.
[[nodiscard]] LoadedSettings load_settings(Store &store, const Settings &fallback,
                                           SavedSet which = saved_settings);

/// Writes `settings` to `store`'s settings file, with the settings in `which`; returns whether it
/// wrote. Leaves a file of a newer build as it is, and writes nothing when the store has no
/// room, keeping the old file.
bool save_settings(Store &store, const Settings &settings, SavedSet which = saved_settings);

} // namespace kinetra_lab
