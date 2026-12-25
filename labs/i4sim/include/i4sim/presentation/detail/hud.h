#pragma once
#include "i4sim/controller.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/math.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
struct HudContent {
    bool statistics{true};
    std::optional<std::size_t> selected_producer;
    std::string_view description;
    std::string_view message;
    double measured_ups{};
    const kinetra::ui::TouchControls<FactoryAction> *controls{};
    double message_age{};
    std::optional<kinetra::ui::Rect> avoid{};
};

kinetra::ui::TouchControls<FactoryAction> touch_controls();

struct HudPlace {
    float left{};
    float scale{};
    float width{};
    float line_top(kinetra::Vec2 viewport, int line) const;
};
HudPlace hud_place(kinetra::Vec2 viewport, const Simulation &simulation, const HudContent &content);

struct HudCounter {
    std::string name;
    std::string value;
    std::string_view card;
    bool dot{};
};

std::vector<HudCounter> totals_counters(const Simulation &simulation, double measured_ups);

struct HudLines {
    int inspection{};
    int description{};
};

HudLines hud_lines(int statistics_lines);

std::vector<std::string> description_lines(kinetra::Vec2 viewport, const HudPlace &place,
                                           const HudContent &content, const HudLines &lines);

kinetra::ui::StatusMessage hud_message(std::string_view message);

std::optional<kinetra::ui::StatusMeter>
ups_meter(kinetra::Vec2 viewport, const Simulation &simulation, const HudContent &content,
          const kinetra::ui::Theme &theme = kinetra::ui::default_theme());

void draw_hud(kinetra::Runtime &runtime, const Simulation &simulation, const HudContent &content);

void explain_hud(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, const Simulation &simulation,
                 const HudContent &content);
void explain_start_button(kinetra::ui::Frame &frame, kinetra::Aabb box);

inline constexpr std::string_view edit_button_card = "i4sim.hud.edit";
kinetra::ui::Rect edit_button_rect(kinetra::GifButton gif = kinetra::GifButton::hidden,
                                   float window_width = roomy_window);
bool on_edit_button(kinetra::Vec2 point, float smallest, kinetra::GifButton gif, float window_width);
void draw_edit_button(kinetra::Runtime &runtime, bool lit,
                      kinetra::GifButton gif = kinetra::GifButton::hidden);

inline constexpr float inspector_title_height = 24;
kinetra::InspectorLayout layout_below_toolbar(const kinetra::DebugMenu &menu, kinetra::Vec2 viewport,
                                              const kinetra::InspectorView &view,
                                              const kinetra::InspectorSnapshot *snapshot, bool frame_times,
                                              kinetra::GifButton gif);

void draw_start_button(kinetra::Runtime &runtime, kinetra::Aabb box, bool lit);
}
