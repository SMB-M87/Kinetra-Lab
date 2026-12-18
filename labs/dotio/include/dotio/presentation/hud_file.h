#pragma once

#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <kinetra/view/ui/placement.h>

#include <optional>
#include <string_view>

/// Where the player put Dotio's HUD (SMB-M87/Kinetra-Lab#943): the small map's and the bars'
/// places, opacity and whether the map is minimized, kept in Dotio's own file. Read and saved
/// only while the set given (kinetra_lab::saved_settings by default) holds
/// kinetra_lab::SavedSetting::dotio_hud.
namespace dotio {

/// The least opacity of a HUD element, so a faded element can still be found; and the step its
/// opacity is counted in.
inline constexpr float least_hud_opacity = 0.3f, hud_opacity_step = 0.1f;

/// The opacity after `opacity` on a press of an opacity button: three hud_opacity_step lower,
/// and back to 1 where that would go below least_hud_opacity, so 1, 0.7, 0.4, 1.
constexpr float next_hud_opacity(float opacity) {
    // Stepped to the ladder's own values, so the steps never drift: a saved opacity off the
    // ladder goes to the rung after the nearest one (0.8 to 0.4, 0.5 to 1).
    if (opacity > 1 - 1.5f * hud_opacity_step)
        return 1 - 3 * hud_opacity_step;
    if (opacity > 1 - 4.5f * hud_opacity_step)
        return 1 - 6 * hud_opacity_step;
    return 1;
}

/// One movable element of the HUD: where it sits, or nothing for its automatic place (today's
/// layout), and how opaque it draws, least_hud_opacity to 1.
struct HudPlace {
    std::optional<kinetra::ui::Placement> placement{};
    float opacity{1};
    bool operator==(const HudPlace &) const = default;
};

/// The places of Dotio's movable HUD: the small map (MAP) and the bars (health, mana and bullet
/// speed as one group). The default is the automatic layout at full opacity.
struct HudPlaces {
    HudPlace map{};
    /// Whether the small map shows only its title row.
    bool map_minimized{};
    HudPlace bars{};
    bool operator==(const HudPlaces &) const = default;
};

/// The store entry that holds the HUD's places.
inline constexpr std::string_view hud_entry = "dotio/hud.json";

/// The format of the HUD's places, `dotio.hud`, version 1: `data` holds `map` and `bars`, each
/// with `opacity` and, when moved, `anchor` (one of `top_left` to `bottom_right`) and `offset`
/// (`[x, y]` in panel pixels); `map` also holds `minimized`.
[[nodiscard]] const kinetra_lab::Document &hud_format();

/// The HUD's saved places, or the automatic ones: when `which` does not hold them, when there is
/// no file or a newer build's, or when the file does not decode (then set aside as
/// `<entry>.unreadable`).
[[nodiscard]] HudPlaces saved_hud(kinetra_lab::Store &store,
                                  kinetra_lab::SavedSet which = kinetra_lab::saved_settings);
/// Saves `places` when `which` holds them and they differ from those in `store`; returns whether
/// it wrote. A newer build's file is kept, and so is a broken one the store had no room to set
/// aside. Throws std::invalid_argument for an opacity outside least_hud_opacity to 1.
bool save_hud(kinetra_lab::Store &store, const HudPlaces &places,
              kinetra_lab::SavedSet which = kinetra_lab::saved_settings);

} // namespace dotio
