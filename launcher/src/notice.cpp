#include "launcher/notice.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/input.h>

#include <algorithm>
#include <utility>

namespace launcher {
namespace {
/// The panel's widest, in panel pixels: room for a data folder's path on a line or two.
constexpr float panel_width = 420;
} // namespace

Notice::Notice(std::string title, std::string text, std::string window)
    : title_(std::move(title)), text_(std::move(text)), window_(std::move(window)) {
}

void Notice::advance(double, const kinetra::Input &input, kinetra::Camera2D &) {
    using kinetra::Key;
    // The gamepad's A and B too: a press of a settings row with A can open a notice (MY DATA).
    if (input.hit(Key::enter) || input.hit(Key::space) || input.hit(Key::escape) || input.hit(Key::pad_a) ||
        input.hit(Key::pad_b) || input.clicked)
        leaving_ = true;
}

void draw_notice(kinetra::Runtime &runtime, const std::string &title, const std::string &text,
                 std::string_view footer) {
    namespace ui = kinetra::ui;
    const auto &theme = runtime.theme();
    const auto viewport = runtime.camera.viewport;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const float padding = theme.metrics.padding * scale;
    const float row = theme.metrics.row_height * scale;
    // As wide as the window leaves, at most panel_width; the text wraps inside the padding.
    const float width = std::min(panel_width * scale, std::max(viewport.x - 2 * padding, 4 * padding));
    const auto lines = ui::wrap_text(theme, ui::TextRole::body, text, (width - 2 * padding) / scale);
    const kinetra::Vec2 size{width, static_cast<float>(lines.size() + 2) * row + 2 * padding};
    const ui::Rect panel{(viewport - size) / 2, size};
    runtime.begin();
    ui::draw_titled_panel(runtime, theme, panel, row, title, {}, scale);
    const float left = panel.left() + padding;
    float y = panel.top() + row + padding;
    for (const auto &line : lines) {
        ui::draw_text(runtime, theme, ui::TextRole::body, line, {left, y}, scale);
        y += row;
    }
    ui::draw_text(runtime, theme, ui::TextRole::small, footer, {left, y}, scale, theme.colors.dim);
    runtime.end();
}

void Notice::render(kinetra::Runtime &runtime) {
    draw_notice(runtime, title_, text_, "Enter, Escape or a click: back");
}

kinetra::SessionRequest Notice::request() const {
    return leaving_ ? kinetra::SessionRequest::configurations : kinetra::SessionRequest::none;
}

} // namespace launcher
