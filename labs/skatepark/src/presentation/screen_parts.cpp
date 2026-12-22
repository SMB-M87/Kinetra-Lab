#include "skatepark/presentation/screen_parts.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr float km_per_hour = 3.6f, strip_margin = 16, button_gap = 5;

}

std::vector<ui::Rect> button_rects(std::span<const ScreenButton> buttons, Vec2 viewport) {
    constexpr float inset = kinetra::SettingsOverlay::toolbar_inset;
    std::vector<ui::Rect> rects(buttons.size());
    constexpr float row = kinetra::SettingsOverlay::toolbar_height;
    const float left = kinetra::SettingsOverlay::help_button_right + inset;
    float right = viewport.x - inset, top = inset;
    for (std::size_t i = buttons.size(); i-- > 0;) {
        const float width = buttons[i].width;
        if (right - width < left && right < viewport.x - inset) {
            right = viewport.x - inset;
            top += row;
        }
        rects[i] = {{right - width, top}, {width, row - 2 * inset}};
        right -= width + button_gap;
    }
    return rects;
}

std::optional<std::size_t> buttons_frame(ui::Frame &frame, std::span<const ScreenButton> buttons,
                                         Vec2 viewport) {
    const auto actions = kinetra::ui_actions(frame.input());
    const Vec2 at = actions.point.position;
    const auto rects = button_rects(buttons, viewport);
    std::optional<std::size_t> pointed;
    float nearest = std::numeric_limits<float>::infinity();
    for (std::size_t i = 0; i < rects.size(); ++i) {
        frame.explain(rects[i], buttons[i].card);
        const ui::Rect reach =
            ui::touch_target(rects[i], ui::touch_minimum(actions.device, frame.input().density));
        const float away = std::abs(at.x - rects[i].center().x);
        if (reach.contains(at) && away < nearest) {
            nearest = away;
            pointed = i;
        }
    }
    if (kinetra::Runtime *runtime = frame.runtime())
        for (std::size_t i = 0; i < rects.size(); ++i)
            ui::draw_text_button(*runtime, frame.theme(), rects[i], buttons[i].label, 1, pointed == i);
    return actions.point.started ? pointed : std::nullopt;
}

std::string measured(float value, int decimals, std::string_view unit) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(decimals) << std::max(value, 0.f) << ' ' << unit;
    return text.str();
}

std::string speed_text(float metres_per_second) {
    return measured(metres_per_second * km_per_hour, 0, "km/h");
}

ui::Rect strip_frame(ui::Frame &frame, Vec2 viewport, ui::FreeSpan span,
                     const std::vector<ui::StatusRow> &rows, std::string_view card) {
    const auto &theme = frame.theme();
    const float room = std::max(0.f, span.width() - 2 * strip_margin);
    float widest = 1;
    for (const auto &row :
         ui::status_strip_layout(theme, rows, {}, std::numeric_limits<float>::max(), 1).rows)
        for (const auto &item : row)
            widest = std::max(widest, item.item.size.x);
    const float scale = std::min(1.f, room / (widest + 2 * theme.metrics.padding));
    const auto layout = ui::status_strip_layout(
        theme, rows, {span.left + strip_margin, viewport.y - strip_margin}, room, scale);
    frame.explain(layout.panel, card);
    if (frame.runtime())
        ui::draw_status_strip(*frame.runtime(), theme, rows, layout, scale);
    return layout.panel;
}

}
