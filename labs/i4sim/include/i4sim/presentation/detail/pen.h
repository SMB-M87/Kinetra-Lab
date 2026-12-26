#pragma once
#include "i4sim/presentation/detail/floor_editor_style.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/ui/cards.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace i4sim {
enum class Align { left, middle, right };

class Pen {
  public:
    explicit Pen(kinetra::Runtime &runtime) : runtime_(runtime), theme_(runtime.theme()) {}

    const kinetra::ui::Theme &theme() const { return theme_; }
    float text(std::string_view text, kinetra::ui::Rect box, float scale, kinetra::Color color,
               Align align = Align::left) const {
        if (!(box.size.x > 0))
            return box.left();
        const float width = drawn_text_width(runtime_, text);
        const float fitting = width > 0 ? std::min(scale, box.size.x / width) : scale;
        const float left = align == Align::left    ? box.left()
                           : align == Align::right ? box.right() - width * fitting
                                                   : box.center().x - width * fitting / 2;
        draw_text(runtime_, text, {left, box.center().y - kinetra::font::cap_height * fitting / 2}, fitting,
                  color);
        return left + width * fitting;
    }
    void lines(std::string_view words, kinetra::ui::Rect box, float scale, kinetra::Color color) const {
        if (words.empty() || !(box.size.x > 0))
            return;
        auto wrapped = kinetra::hud::wrap(words, box.size.x / scale);
        while (float(wrapped.size()) * editor_style::note_line * scale > box.size.y) {
            scale *= 0.95f;
            wrapped = kinetra::hud::wrap(words, box.size.x / scale);
        }
        const float line = editor_style::note_line * scale;
        const float top = box.center().y - float(wrapped.size()) * line / 2;
        for (std::size_t i = 0; i < wrapped.size(); ++i)
            text(wrapped[i], {{box.left(), top + float(i) * line}, {box.size.x, line}}, scale, color,
                 Align::right);
    }
    float name(std::string_view name, kinetra::ui::Rect box, float scale, float smallest,
               kinetra::Color color) const {
        constexpr auto role = kinetra::ui::TextRole::body;
        auto measuring = theme_;
        if (!runtime_.renderer().text_available())
            measuring.font = kinetra::ui::FontStyle::pixel;
        const float room = box.size.x / smallest * theme_.style(role).size;
        return text(kinetra::ui::clipped_name(measuring, role, name, room), box, scale, color);
    }
    void frame(kinetra::ui::Rect rect, kinetra::Color fill, kinetra::Color border, float width = 1,
               float radius = 0) const {
        kinetra::ui::draw_frame(runtime_, rect,
                                {.fill = fill, .border = border, .border_width = width, .radius = radius}, 1);
    }
    void panel(kinetra::ui::Rect rect, std::string_view title, float unit) const {
        const auto &colors = theme_.colors;
        frame(rect, colors.surface, colors.border);
        const kinetra::ui::Rect bar{rect.corner, {rect.size.x, editor_style::title_bar * unit}};
        frame(bar, colors.title_bar, colors.border);
        text(title, kinetra::ui::inset(bar, {10 * unit, 0}), editor_style::body * unit, colors.bright);
    }
    void button(kinetra::ui::Rect rect, std::string_view label, float scale, bool lit,
                kinetra::Color color) const {
        const auto &colors = theme_.colors;
        frame(rect, colors.button, lit ? colors.accent : colors.border);
        text(label, kinetra::ui::inset(rect, {4, 0}), scale, color, Align::middle);
    }
    void chosen(kinetra::ui::Rect rect) const { frame(rect, theme_.colors.band, theme_.colors.accent); }

  private:
    kinetra::Runtime &runtime_;
    const kinetra::ui::Theme &theme_;
};
}
