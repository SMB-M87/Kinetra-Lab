#pragma once

#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <cstddef>
#include <optional>
#include <string_view>

/// Dotio's own saved settings (SMB-M87/Kinetra-Lab#475, step 4): the difficulty last started,
/// which the launcher and `kinetra_dotio` start with when no `--difficulty` is given. Read and
/// saved only while the set given (kinetra_lab::saved_settings by default) holds
/// kinetra_lab::SavedSetting::dotio_difficulty.
namespace dotio {

/// The store entry that holds Dotio's settings.
inline constexpr std::string_view settings_entry = "dotio/settings.json";

/// The format of Dotio's settings, `dotio.settings`, version 1: `data` holds `difficulty`,
/// one of `easy`, `medium`, `hard` and `legendary`.
[[nodiscard]] const kinetra_lab::Document &settings_format();

/// The difficulty last started, as an index into difficulty_names(), or nothing: when `which`
/// does not hold it, when there is no file or a newer build's, or when the file does not
/// decode (then set aside as `<entry>.unreadable`).
[[nodiscard]] std::optional<std::size_t>
saved_difficulty(kinetra_lab::Store &store, kinetra_lab::SavedSet which = kinetra_lab::saved_settings);
/// Saves `difficulty` (an index into difficulty_names()) as the one last started, when `which`
/// holds it and it differs from the one in `store`; returns whether it wrote. Throws
/// std::invalid_argument for an index outside difficulty_names().
bool save_difficulty(kinetra_lab::Store &store, std::size_t difficulty,
                     kinetra_lab::SavedSet which = kinetra_lab::saved_settings);

} // namespace dotio
