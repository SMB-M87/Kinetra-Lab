#include "skatepark/presentation/screen_parts.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr float km_per_hour = 3.6f, strip_margin = 16, button_gap = 5, least_share = 0.84f, next_row = 36;

bool taps(const kinetra::Finger &finger, float density) {
    return finger.ended && finger.farthest <= kinetra::GestureThresholds{}.tap_slop_at(density);
}

bool belongs_to_gif(const kinetra::SettingsOverlay &settings, Vec2 point, kinetra::Device device,
                    float density) {
    return kinetra::SettingsOverlay::toolbar_at(point, device, density, settings.gif_button(),
                                                settings.debug_button()) == kinetra::ToolbarButton::gif;
}

std::optional<std::size_t> pressed_by(const kinetra::Input &input, const kinetra::SettingsOverlay &settings,
                                      const kinetra::PointState &point, kinetra::Device device,
                                      std::span<const ui::Rect> rects) {
    if (point.started && !belongs_to_gif(settings, point.position, ui::pointing_device(input), input.density))
        return ui::touch_hit(rects, point.position, ui::touch_minimum(device, input.density));
    for (const auto &finger : input.fingers)
        if (taps(finger, input.density) &&
            !belongs_to_gif(settings, finger.position, kinetra::Device::touch, input.density))
            if (const auto hit = ui::touch_hit(rects, finger.position,
                                               ui::touch_minimum(kinetra::Device::touch, input.density)))
                return hit;
    return std::nullopt;
}

}

std::vector<ui::Rect> button_rects(std::span<const ScreenButton> buttons, Vec2 viewport) {
    constexpr float inset = kinetra::SettingsOverlay::toolbar_inset;
    std::vector<ui::Rect> rects(buttons.size());
    constexpr float row = kinetra::SettingsOverlay::toolbar_height;
    const float left = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).right() + button_gap;
    float words = 0;
    for (const auto &button : buttons)
        words += button.width;
    const float gaps = button_gap * static_cast<float>(std::max<std::size_t>(buttons.size(), 1) - 1);
    const float room = (viewport.x - inset - left - gaps) / words;
    const float share = room < least_share ? 1.f : std::min(room, 1.f);
    float right = viewport.x - inset, top = inset;
    for (std::size_t i = buttons.size(); i-- > 0;) {
        const float width = share * buttons[i].width;
        if (right - width < left - 0.01f && right < viewport.x - inset) {
            right = viewport.x - inset;
            top += next_row;
        }
        rects[i] = {{right - width, top}, {width, row - 2 * inset}};
        right -= width + button_gap;
    }
    return rects;
}

Vec2 frame_times_origin(std::span<const ui::Rect> buttons, Vec2 viewport) {
    float top = kinetra::SettingsOverlay::toolbar_height;
    for (const auto &button : buttons)
        top = std::max(top, button.bottom() + kinetra::SettingsOverlay::toolbar_inset);
    return kinetra::FrameTimeGraph::origin(viewport) + Vec2{0, top};
}

std::optional<std::size_t> buttons_frame(ui::Frame &frame, const kinetra::SettingsOverlay &settings,
                                         std::span<const ScreenButton> buttons, Vec2 viewport) {
    const auto actions = kinetra::ui_actions(frame.input());
    const auto rects = button_rects(buttons, viewport);
    for (std::size_t i = 0; i < rects.size(); ++i)
        frame.explain(rects[i], buttons[i].card);
    const auto pressed = pressed_by(frame.input(), settings, actions.point, actions.device, rects);
    const auto lit = pressed ? pressed
                             : ui::touch_hit(rects, actions.point.position,
                                             ui::touch_minimum(actions.device, frame.input().density));
    if (kinetra::Runtime *runtime = frame.runtime())
        for (std::size_t i = 0; i < rects.size(); ++i)
            ui::draw_text_button(*runtime, frame.theme(), rects[i], buttons[i].label, 1, lit == i);
    return pressed;
}

bool another_finger_taps_gif(const kinetra::SettingsOverlay &settings, const kinetra::Input &input) {
    return !settings.gif_pressed() && std::ranges::any_of(input.fingers, [&](const kinetra::Finger &finger) {
        return taps(finger, input.density) &&
               belongs_to_gif(settings, finger.position, kinetra::Device::touch, input.density);
    });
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
