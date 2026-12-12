#pragma once

// The settings a run keeps between runs (SMB-M87/Kinetra-Lab#475, step 4): the one list that
// names them, and the run's settings file `settings.json` in the run's store. Headless: plain
// values and their JSON, no Kinetra types; the run's settings that the labs share
// (kinetra_lab::RunSettings in kinetra_lab/guide.h) fill and read them.

#include "kinetra_lab/storage.h"

#include <nlohmann/json.hpp>

#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace kinetra_lab {

/// A setting a run can keep between runs.
enum class SavedSetting {
    /// CALM MODE (kinetra::Accessibility::calm), which every lab of a run shares.
    calm_mode,
    /// SOUND: whether it plays and its volume (kinetra::SoundSettings), shared like CALM MODE.
    sound,
    /// Per lab, whether its tour has started once and so no longer starts by itself
    /// (GuideMemory::tour_due).
    tour_seen,
    /// Per lab, the hints that went: done, dismissed, or skipped with the tour
    /// (GuideMemory::hints).
    hints_gone,
    /// Dotio's last difficulty, in Dotio's own file (dotio/presentation/settings_file.h).
    dotio_difficulty,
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
                                         SavedSetting::tour_seen, SavedSetting::hints_gone,
                                         SavedSetting::dotio_difficulty};

/// Whether `setting` is in saved_settings.
constexpr bool saved(SavedSetting setting) {
    return saved_settings.has(setting);
}

/// The entry of the run's shared settings in the run's store.
inline constexpr std::string_view settings_entry = "settings.json";

/// What the settings file keeps of one lab's guide.
struct GuideSettings {
    /// Whether the lab's tour still starts by itself (GuideMemory::tour_due).
    bool tour_due{true};
    /// The ids of the lab's hints that went, in the order they went.
    std::vector<std::string> hints_gone{};

    bool operator==(const GuideSettings &) const = default;
};

/// What the settings file holds. Its sound values have no defaults of their own: a reader
/// passes Kinetra's (RunSettings in kinetra_lab/guide.h), so the defaults live in one place.
struct Settings {
    /// CALM MODE.
    bool calm{};
    /// Whether sound plays.
    bool sound_on{};
    /// The master volume, 0 to 1.
    float volume{};
    /// Each lab's guide by the lab's name (`demo`, `dotio`, `i4sim`, `evo`).
    std::map<std::string, GuideSettings, std::less<>> guides{};

    bool operator==(const Settings &) const = default;
};

/// The format of the settings file: `kinetra-lab.settings`, version 1.
[[nodiscard]] const Document &settings_format();

/// The data of the settings file for `settings`: only the settings in `which` (saved_settings),
/// so a setting left out of it is not written. A lab's guide at its defaults is left out.
[[nodiscard]] nlohmann::json settings_data(const Settings &settings, SavedSet which = saved_settings);

/// `fallback` with what `data` holds of the settings in `which` (saved_settings); a setting the
/// data lacks, or one not in `which`, keeps the fallback's value. Throws std::invalid_argument
/// when `data` is not an object or a value it holds has the wrong type or range (a volume
/// outside 0 to 1).
[[nodiscard]] Settings settings_from(const nlohmann::json &data, Settings fallback,
                                     SavedSet which = saved_settings);

/// `guide` with the progress of `other`: a tour seen in either is seen, and the hints gone in
/// `other` but not in `guide` are added after its own. Progress only moves forward, so two runs
/// over one store keep each other's.
[[nodiscard]] GuideSettings merged(GuideSettings guide, const GuideSettings &other);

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
