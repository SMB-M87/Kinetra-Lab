#pragma once

#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <kinetra/view/ui/placement.h>

#include <optional>
#include <string_view>

namespace dotio {

inline constexpr float least_hud_opacity = 0.3f, hud_opacity_step = 0.1f;

constexpr float next_hud_opacity(float opacity) {
    if (opacity > 1 - 1.5f * hud_opacity_step)
        return 1 - 3 * hud_opacity_step;
    if (opacity > 1 - 4.5f * hud_opacity_step)
        return 1 - 6 * hud_opacity_step;
    return 1;
}

struct HudPlace {
    std::optional<kinetra::ui::Placement> placement{};
    float opacity{1};
    bool operator==(const HudPlace &) const = default;
};

struct HudPlaces {
    HudPlace map{};
    bool map_minimized{};
    HudPlace bars{};
    bool operator==(const HudPlaces &) const = default;
};

inline constexpr std::string_view hud_entry = "dotio/hud.json";

[[nodiscard]] const kinetra_lab::Document &hud_format();

[[nodiscard]] HudPlaces saved_hud(kinetra_lab::Store &store,
                                  kinetra_lab::SavedSet which = kinetra_lab::saved_settings);
bool save_hud(kinetra_lab::Store &store, const HudPlaces &places,
              kinetra_lab::SavedSet which = kinetra_lab::saved_settings);

}
