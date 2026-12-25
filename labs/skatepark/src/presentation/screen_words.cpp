#include "skatepark/presentation/screen_words.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Runtime;
using kinetra::Vec2;

kinetra::Aabb box(ui::Rect rect) {
    return {rect.corner, rect.corner + rect.size};
}

ui::Rect around(Vec2 middle, float reach) {
    return {middle - Vec2{reach, reach}, Vec2{reach, reach} * 2};
}

ui::Theme without_panels(ui::Theme theme) {
    auto &colors = theme.colors;
    for (auto *color : {&colors.surface, &colors.title_bar, &colors.border, &colors.rule, &colors.band,
                        &colors.section, &colors.button, &colors.accent, &theme.metrics.shadow})
        color->a = 0;
    return theme;
}

ui::Rect with_shadow(const ui::Theme &theme, ui::Rect panel) {
    const auto &metrics = theme.metrics;
    return ui::inset(panel, -(metrics.shadow_blur + metrics.shadow_offset.x + metrics.shadow_offset.y));
}

ui::Rect label_area(ui::Frame &frame, const ui::TouchControlState &control, float scale) {
    const auto &theme = frame.theme();
    const bool stick = control.kind == ui::TouchControlKind::stick;
    const auto role = stick ? ui::TextRole::small : ui::TextRole::body;
    const Vec2 size = Vec2{ui::drawn_text_width(*frame.runtime(), theme, role, control.label),
                           ui::text_height(theme, role)} *
                      scale;
    const Vec2 middle =
        stick ? control.origin - Vec2{0, control.radius + theme.metrics.gap * scale + size.y / 2}
              : control.center;
    return ui::inset({middle - size / 2, size}, -size.y / 2);
}

}

void ScreenWords::make_way(ui::Frame &frame, ui::Rect panel) {
    const auto covered = [&](ui::Rect area) { return box(area).overlaps(box(panel)); };
    if (std::ranges::any_of(waiting_,
                            [&](const Waiting &each) { return std::ranges::any_of(each.areas, covered); }))
        draw(*frame.runtime(), frame.theme());
}

void ScreenWords::add(ui::Rect area, Words words) {
    waiting_.push_back({{area}, std::move(words)});
}

void ScreenWords::add_with_icon(std::vector<ui::Rect> areas, Words words) {
    waiting_.insert(waiting_.begin(), {std::move(areas), std::move(words)});
}

void ScreenWords::draw(Runtime &runtime, const ui::Theme &theme) {
    const auto words_only = without_panels(theme);
    for (const auto &each : std::exchange(waiting_, {}))
        each.words(runtime, words_only);
}

void draw_button(ui::Frame &frame, ui::Rect rect, std::string text, const ui::FrameStyle &style,
                 kinetra::Color color, ScreenWords &words) {
    words.make_way(frame, rect);
    ui::draw_frame(*frame.runtime(), rect, style, 1);
    const Vec2 size{ui::drawn_text_width(*frame.runtime(), frame.theme(), ui::TextRole::body, text),
                    rect.size.y};
    const kinetra::Aabb written = box({rect.center() - size / 2, size}).merged(box(rect));
    words.add({written.min, written.max - written.min},
              [rect, text = std::move(text), color](Runtime &runtime, const ui::Theme &theme) {
                  ui::draw_text_button(runtime, theme, rect, text, 1, ui::control_frame(theme, false), color);
              });
}

void draw_button(ui::Frame &frame, ui::Rect rect, std::string text, bool lit, ScreenWords &words) {
    const auto &theme = frame.theme();
    draw_button(frame, rect, std::move(text), ui::control_frame(theme, lit),
                lit ? theme.colors.bright : theme.colors.text, words);
}

void draw_strip(ui::Frame &frame, const std::vector<ui::StatusRow> &rows, const ui::StatusStripLayout &layout,
                float scale, ScreenWords &words) {
    words.make_way(frame, with_shadow(frame.theme(), layout.panel));
    auto panels = rows, written = rows;
    for (auto &row : panels)
        for (auto &item : row) {
            item.name.clear();
            item.value.clear();
        }
    for (auto &row : written)
        for (auto &item : row) {
            item.meter.reset();
            if (item.dot)
                item.dot->a = 0;
        }
    ui::draw_status_strip(*frame.runtime(), frame.theme(), panels, layout, scale);
    words.add(layout.panel,
              [written = std::move(written), layout, scale](Runtime &runtime, const ui::Theme &theme) {
                  ui::draw_status_strip(runtime, theme, written, layout, scale);
              });
}

void draw_controls(ui::Frame &frame, std::span<const ui::TouchControlState> controls, Vec2 viewport,
                   ScreenWords &words) {
    const float scale = ui::touch_scale(viewport);
    for (const auto &control : controls) {
        const bool stick = control.kind == ui::TouchControlKind::stick;
        words.make_way(frame, around(stick ? control.origin : control.center, control.radius));
        if (stick)
            words.make_way(frame, around(control.origin + control.knob, control.radius / 2));
        auto panel = control;
        panel.label.clear();
        ui::draw_touch_controls(*frame.runtime(), frame.theme(), {&panel, 1}, scale);
        if (control.label.empty())
            continue;
        words.add(label_area(frame, control, scale),
                  [control, scale](Runtime &runtime, const ui::Theme &theme) {
                      ui::draw_touch_controls(runtime, theme, {&control, 1}, scale);
                  });
    }
}

void draw_settings(ui::Frame &frame, const kinetra::SettingsOverlay &settings, Vec2 pointer,
                   ScreenWords &words) {
    using Overlay = kinetra::SettingsOverlay;
    if (settings.visible()) {
        words.draw(*frame.runtime(), frame.theme());
        settings.draw(*frame.runtime());
        return;
    }
    std::vector<ui::Rect> cells{Overlay::toolbar_cell(0, Overlay::settings_button_right)};
    if (settings.gif_button() == kinetra::GifButton::shown)
        cells.push_back(Overlay::gif_cell(settings.gif_button()));
    for (const ui::Rect cell : cells) {
        const ui::Rect button = ui::inset(cell, Overlay::toolbar_inset);
        words.make_way(frame, button);
        ui::draw_frame(*frame.runtime(), button, ui::control_frame(frame.theme(), cell.contains(pointer)), 1);
    }
    words.add_with_icon(std::move(cells), [&settings](Runtime &runtime, const ui::Theme &theme) {
        settings.draw(runtime, theme);
    });
    words.make_way(frame, Overlay::help_rect());
}

}
