#pragma once

#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace dotio {

inline constexpr std::string_view settings_entry = "dotio/settings.json";

[[nodiscard]] const kinetra_lab::Document &settings_format();

[[nodiscard]] std::optional<std::size_t>
saved_difficulty(kinetra_lab::Store &store, kinetra_lab::SavedSet which = kinetra_lab::saved_settings);
bool save_difficulty(kinetra_lab::Store &store, std::size_t difficulty,
                     kinetra_lab::SavedSet which = kinetra_lab::saved_settings);

inline constexpr bool ghost_by_default = true;

[[nodiscard]] bool saved_ghost(kinetra_lab::Store &store,
                               kinetra_lab::SavedSet which = kinetra_lab::saved_settings);
bool save_ghost(kinetra_lab::Store &store, bool shown,
                kinetra_lab::SavedSet which = kinetra_lab::saved_settings);

}
