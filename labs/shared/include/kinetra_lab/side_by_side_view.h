#pragma once

#include "kinetra_lab/side_by_side.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>

namespace kinetra_lab {

struct PairedColors {
    kinetra::Color a{}, b{};
};

inline constexpr float measure_padding = 10, measure_line = 14, measure_bar = 8, measure_value_width = 52,
                       measure_cell_width = 120;

inline void draw_paired_measures(kinetra::Runtime &runtime, kinetra::ui::Rect rect, bool band,
                                 std::span<const PairedMeasure> rows, std::string_view heading,
                                 PairedColors colors) {
    namespace ui = kinetra::ui;
    using kinetra::Vec2;
    const auto &theme = ui::overlay_theme(runtime);
    const auto &palette = theme.colors;
    ui::draw_frame(runtime, rect, {.fill = palette.surface, .border = palette.border, .border_width = 1}, 1);
    const auto text = [&](std::string_view line, Vec2 at, kinetra::Color color) {
        ui::draw_text(runtime, theme, ui::TextRole::small, line, at, 1, color);
    };
    const auto value_color = [&](const PairedMeasure &row, Better side) {
        return better(row) == side ? palette.bright : palette.text;
    };
    const float left = rect.left() + measure_padding;
    text(heading, {left, rect.top() + measure_padding}, palette.dim);
    if (band) {
        const auto fitting =
            static_cast<std::size_t>(std::max(1.f, (rect.size.x - 2 * measure_padding) / measure_cell_width));
        const std::size_t shown = std::min(rows.size(), fitting);
        const float cell = (rect.size.x - 2 * measure_padding) / float(std::max<std::size_t>(shown, 1));
        const float top = rect.top() + measure_padding + 2 * measure_line;
        for (std::size_t i = 0; i < shown; ++i) {
            const auto &row = rows[i];
            const float x = left + cell * float(i);
            text(row.name, {x, top}, palette.dim);
            ui::draw_frame(runtime, {{x, top + measure_line + 2}, {measure_bar, measure_bar}},
                           {.fill = colors.a}, 1);
            text(measure_text(row.a), {x + measure_bar + 6, top + measure_line}, value_color(row, Better::a));
            ui::draw_frame(runtime, {{x, top + 2 * measure_line + 2}, {measure_bar, measure_bar}},
                           {.fill = colors.b}, 1);
            text(measure_text(row.b), {x + measure_bar + 6, top + 2 * measure_line},
                 value_color(row, Better::b));
        }
        return;
    }
    const float bar_room = std::max(8.f, rect.size.x - 2 * measure_padding - measure_value_width);
    float y = rect.top() + measure_padding + 2 * measure_line;
    for (const auto &row : rows) {
        if (y + 3 * measure_line > rect.bottom())
            break;
        text(row.name, {left, y}, palette.dim);
        y += measure_line;
        const double most = std::max({row.a, row.b, 1.0});
        for (const auto side : {Better::a, Better::b}) {
            const double value = side == Better::a ? row.a : row.b;
            const float length = std::max(2.f, float(std::max(0.0, value) / most) * bar_room);
            ui::draw_frame(runtime, {{left, y + 3}, {length, measure_bar}},
                           {.fill = side == Better::a ? colors.a : colors.b}, 1);
            text(measure_text(value), {rect.right() - measure_padding - measure_value_width + 6, y},
                 value_color(row, side));
            y += measure_line;
        }
        y += measure_line / 2;
    }
}
}
