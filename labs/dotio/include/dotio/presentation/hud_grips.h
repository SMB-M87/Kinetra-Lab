#pragma once
// The grips of Dotio's HUD (SMB-M87/Kinetra-Lab#943, mockup C): in play, without an edit mode,
// a small grip beside the small map (MAP) and one beside the bars (BARS) moves them, and an
// opacity button under the bars' grip fades the bars. The map's own buttons (minimize and
// opacity) are in its title row (press_map()). The kit's grip (kinetra/runtime/ui/grip.h) does
// the drag; this file says where the grips are, turns a drop into a HudPlaces placement and
// keeps the press from the world.

#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/grip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/ui/theme.h>

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace kinetra {
class Runtime;
}

namespace dotio {

/// The explain cards of the grips and the bars' opacity button (labs/dotio/docs/cards.md).
inline constexpr std::string_view map_grip_card = "dotio.hud.map_grip",
                                  bars_grip_card = "dotio.hud.bars_grip",
                                  bars_opacity_card = "dotio.hud.bars_opacity";

/// What the HUD's grips keep from frame to frame; the session owns one. A new one holds no drag.
struct HudGrips {
    kinetra::ui::GripState map{}, bars{};
    /// Where a grip's press began and how far the pointer has gone from there since, so a
    /// press that never moved drops nothing, even where the kit snaps the element.
    struct Travel {
        kinetra::Vec2 from{};
        float farthest{};
    };
    Travel map_travel{}, bars_travel{};
    kinetra::ui::FrameState frame{};
};

/// How far, in logical pixels, a grip's pointer must go from its press before the release
/// drops the element: a tap or a click that shakes less than this keeps the place it had.
inline constexpr float grip_dead_zone = 3;

/// The elements the grips move this frame and where they may go: the small map's panel
/// (MapLayout::corner) and the bars (HudLayout::bars_group), each none while its grip is
/// hidden. The map's grip hides with the small map (under the large map, while the inspector
/// shows) and while it is minimized, which folds it against a side edge; the bars' grip under
/// the large map. The session hides both behind the settings panel.
struct HudGripLayout {
    std::optional<kinetra::ui::Rect> map{}, bars{};
    /// The window the elements are tied to and kept inside (hud_area(), hud_bounds()), with the
    /// window's margin to snap to.
    kinetra::ui::GripArea area{};
    /// The panel pixels' scale, kinetra::DebugMenu::scale().
    float scale{1};
};

/// The grips' layout for `places` in `viewport` at `theme`'s sizes, beside `controls` as the
/// HUD is laid out (hud_layout(), map_layout()).
HudGripLayout hud_grip_layout(Application &application, const kinetra::ui::Theme &theme,
                              kinetra::Vec2 viewport, bool inspecting,
                              const kinetra::ui::TouchControls<Action> *controls, const HudPlaces &places);

/// The rectangle of the bars' opacity button: under the bars' grip, of the same size.
kinetra::ui::Rect bars_opacity_rect(kinetra::ui::Rect grip);

/// What the grips and the bars' opacity button did this frame.
struct HudPress {
    /// A grip or the button holds the pointer: keep the press from the map and the world, so it
    /// never shoots, moves the player or opens the large map.
    bool taken{};
    /// `places` changed (a drop that moved an element, a press on the opacity button): save
    /// them.
    bool changed{};
    /// The fingers on a grip or on the bars' opacity button: keep them from the touch sticks,
    /// while a finger elsewhere still moves and aims.
    std::vector<std::int64_t> fingers{};
};

/// The grips' answer to `input` (the session's, before the map's and the world's): a drag of a
/// grip moves its element, and its release ties the element to its nearest anchor in `places`
/// (kinetra::ui::placement_of()). A press and release that moved nothing leaves `places` as it
/// was, so a click never turns an automatic place into a saved one. A press on the bars'
/// opacity button steps HudPlaces::bars' opacity (next_hud_opacity()).
HudPress press_hud(Application &application, const kinetra::ui::Theme &theme, const kinetra::Input &input,
                   kinetra::Vec2 viewport, bool inspecting,
                   const kinetra::ui::TouchControls<Action> *controls, HudGrips &grips, HudPlaces &places);

/// `places` with each running drag of `grips` shown: the dragged element at its nearest anchor,
/// where render() draws it while the drag runs.
HudPlaces shown_places(const HudGrips &grips, const HudPlaces &places, kinetra::Vec2 viewport);

/// Draws the grips and the bars' opacity button for `places` (shown_places()) at full opacity,
/// over the HUD.
void draw_hud_grips(kinetra::Runtime &runtime, Application &application, bool inspecting,
                    const kinetra::ui::TouchControls<Action> *controls, const HudPlaces &places);

/// Registers the grips and the bars' opacity button with `frame` for explain mode, where
/// draw_hud_grips() draws them. Draws nothing and takes no press.
void explain_hud_grips(kinetra::ui::Frame &frame, Application &application, kinetra::Vec2 viewport,
                       bool inspecting, const kinetra::ui::TouchControls<Action> *controls,
                       const HudPlaces &places);

} // namespace dotio
