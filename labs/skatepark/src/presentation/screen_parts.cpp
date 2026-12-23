#include "skatepark/presentation/screen_parts.h"

#include <kinetra/runtime/engine.h>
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

constexpr float km_per_hour = 3.6f, strip_margin = 16, button_gap = 5, least_share = 0.78f;

std::optional<std::size_t> pressed_by(const kinetra::Input &input, const kinetra::PointState &point,
                                      kinetra::Device device, std::span<const ui::Rect> rects) {
    if (point.started)
        return ui::touch_hit(rects, point.position, ui::touch_minimum(device, input.density));
    const float still = kinetra::GestureThresholds{}.tap_slop_at(input.density);
    for (const auto &finger : input.fingers)
        if (finger.ended && finger.farthest <= still)
            if (const auto hit = ui::touch_hit(rects, finger.position,
                                               ui::touch_minimum(kinetra::Device::touch, input.density)))
                return hit;
    return std::nullopt;
}

}

std::vector<ui::Rect> button_rects(std::span<const ScreenButton> buttons, Vec2 viewport,
                                   kinetra::GifButton gif) {
    using Bar = kinetra::SettingsOverlay;
    const float left = std::max(Bar::help_button_right, Bar::gif_cell(gif).right()) + button_gap;
    const float room = viewport.x - Bar::toolbar_inset - left;
    const auto share_of = [room](std::span<const ScreenButton> row) {
        float wide = 0;
        for (const auto &button : row)
            wide += button.width;
        return std::max(room - button_gap * static_cast<float>(row.size() - 1), 0.f) / wide;
    };
    std::vector<ui::Rect> rects;
    rects.reserve(buttons.size());
    float top = Bar::toolbar_inset, share = 1;
    while (rects.size() < buttons.size()) {
        const auto rest = buttons.subspan(rects.size());
        std::size_t taken = rest.size();
        while (taken > 1 && share_of(rest.first(taken)) < least_share)
            --taken;
        const auto row = rest.first(taken);
        share = taken < rest.size() ? share_of(row) : std::min(share_of(row), share);
        float at = viewport.x - Bar::toolbar_inset + button_gap;
        for (const auto &button : row)
            at -= share * button.width + button_gap;
        for (const auto &button : row) {
            const float width = share * button.width;
            rects.push_back({{at, top}, {width, Bar::toolbar_height - 2 * Bar::toolbar_inset}});
            at += width + button_gap;
        }
        top += Bar::toolbar_height;
    }
    return rects;
}

std::optional<std::size_t> buttons_frame(ui::Frame &frame, std::span<const ScreenButton> buttons,
                                         Vec2 viewport, kinetra::GifButton gif) {
    const auto actions = kinetra::ui_actions(frame.input());
    const auto rects = button_rects(buttons, viewport, gif);
    for (std::size_t i = 0; i < rects.size(); ++i)
        frame.explain(rects[i], buttons[i].card);
    const auto pressed = pressed_by(frame.input(), actions.point, actions.device, rects);
    const auto lit = pressed ? pressed
                             : ui::touch_hit(rects, actions.point.position,
                                             ui::touch_minimum(actions.device, frame.input().density));
    if (kinetra::Runtime *runtime = frame.runtime())
        for (std::size_t i = 0; i < rects.size(); ++i)
            ui::draw_text_button(*runtime, frame.theme(), rects[i], buttons[i].label, 1, lit == i);
    return pressed;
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
