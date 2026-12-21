#pragma once
#include "i4sim/controller.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/math.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim {
struct HudContent {
    bool statistics{true};
    std::optional<std::size_t> selected_producer;
    std::string_view description;
    std::string_view message;
    double measured_ups{};
    const kinetra::ui::TouchControls<FactoryAction> *controls{};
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
    std::string text;
    std::string_view card;
};

struct HudLines {
    int message{};
    int inspection{};
    int description{};
};

HudLines hud_lines(int message_lines);

struct UpsMeter {
    kinetra::ui::Rect track;
    float filled{};
};
std::optional<UpsMeter> ups_meter(kinetra::Vec2 viewport, const Simulation &simulation,
                                  const HudContent &content);

void draw_hud(kinetra::Runtime &runtime, const Simulation &simulation, const HudContent &content);

void explain_hud(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, const Simulation &simulation,
                 const HudContent &content);
void explain_start_button(kinetra::ui::Frame &frame, kinetra::Aabb box);

void draw_start_button(kinetra::Runtime &runtime, kinetra::Aabb box, bool lit);
}
