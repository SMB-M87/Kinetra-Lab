#pragma once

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

inline constexpr std::string_view map_grip_card = "dotio.hud.map_grip",
                                  bars_grip_card = "dotio.hud.bars_grip",
                                  bars_opacity_card = "dotio.hud.bars_opacity";

struct HudGrips {
    kinetra::ui::GripState map{}, bars{};
    struct Travel {
        kinetra::Vec2 from{};
        float farthest{};
    };
    Travel map_travel{}, bars_travel{};
    kinetra::ui::FrameState frame{};
};

inline constexpr float grip_dead_zone = 3;

struct HudGripLayout {
    std::optional<kinetra::ui::Rect> map{}, bars{};
    kinetra::ui::GripArea area{};
    float scale{1};
};

HudGripLayout hud_grip_layout(Application &application, const kinetra::ui::Theme &theme,
                              kinetra::Vec2 viewport, bool inspecting,
                              const kinetra::ui::TouchControls<Action> *controls, const HudPlaces &places);

kinetra::ui::Rect bars_opacity_rect(kinetra::ui::Rect grip);

struct HudPress {
    bool taken{};
    bool changed{};
    std::vector<std::int64_t> fingers{};
};

HudPress press_hud(Application &application, const kinetra::ui::Theme &theme, const kinetra::Input &input,
                   kinetra::Vec2 viewport, bool inspecting,
                   const kinetra::ui::TouchControls<Action> *controls, HudGrips &grips, HudPlaces &places);

HudPlaces shown_places(const HudGrips &grips, const HudPlaces &places, kinetra::Vec2 viewport);

void draw_hud_grips(kinetra::Runtime &runtime, Application &application, bool inspecting,
                    const kinetra::ui::TouchControls<Action> *controls, const HudPlaces &places);

void explain_hud_grips(kinetra::ui::Frame &frame, Application &application, kinetra::Vec2 viewport,
                       bool inspecting, const kinetra::ui::TouchControls<Action> *controls,
                       const HudPlaces &places);

}
