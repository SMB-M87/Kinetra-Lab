// The mockups of the launcher as cards (SMB-M87/Kinetra-Lab#937): three layouts, each as the
// first page (a card per lab) and Demo's page (a card per scenario), with the pointer over one
// card and its larger overlay. Every picture on a card is a frame the session itself drew at
// capture_seed; the cards, the overlay and the buttons are drawn with Kinetra's UI kit in the
// launcher's theme. Rendered only by name, for the user's choice.
#include "capture/scenes/launcher_cards.h"
#include "capture/stage.h"
#include "demo/scenario.h"
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace capture {
namespace {
using kinetra::Color;
using kinetra::RgbaImage;
using kinetra::Vec2;
using kinetra::ui::Icon;
using kinetra::ui::Rect;
using kinetra::ui::TextRole;
using kinetra::ui::Theme;
using Image = std::shared_ptr<const RgbaImage>;

/// Screen pixels per panel pixel: the kit at a 1080p window.
constexpr float s = 2.5f;
constexpr Color backdrop{0.035f, 0.045f, 0.07f, 1};

/// One card's content: its picture, its name, the lab's accent, and what the overlay says.
struct CardData {
    Image still;
    std::string name;
    std::string text;
    std::optional<Color> accent;
};

/// The middle 1/`zoom` of the frame the stage's session draws now, scaled down by `factor` with
/// a box filter.
Image grab(Stage &stage, int factor, int zoom = 1) {
    stage.render();
    const auto &frame = stage.runtime().reader().frame();
    const int region_x = frame.width / zoom, region_y = frame.height / zoom;
    const int left = (frame.width - region_x) / 2, top = (frame.height - region_y) / 2;
    const int width = region_x / factor, height = region_y / factor;
    const auto index = [](int x, int y, int row) {
        return ((static_cast<std::size_t>(y) * static_cast<std::size_t>(row)) + static_cast<std::size_t>(x)) *
               4;
    };
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (std::size_t c = 0; c < 4; ++c) {
                int sum = 0;
                for (int dy = 0; dy < factor; ++dy)
                    for (int dx = 0; dx < factor; ++dx)
                        sum +=
                            frame.rgba[index(left + (x * factor) + dx, top + (y * factor) + dy, frame.width) +
                                       c];
                pixels[index(x, y, width) + c] = static_cast<std::uint8_t>(sum / (factor * factor));
            }
    return std::make_shared<const RgbaImage>(width, height, pixels);
}

/// Demo's scenario `index` after `seconds`, scaled down by `factor`.
Image demo_still(Stage &stage, std::size_t index, double seconds, int factor) {
    stage.start(launcher::Variant::demo, index);
    stage.wait(seconds);
    // Demo draws its arena in the middle of the window: the still shows the arena.
    return grab(stage, factor, 2);
}

constexpr std::size_t maze = 2, doorway = 3, circle = 6;

/// The four labs as cards: the launcher's registrations give the name, the text and the accent;
/// the pictures are the sessions' own frames (Evo's is a plain card: the launcher's still).
std::vector<CardData> lab_cards(Stage &stage) {
    const auto registrations = launcher::applications(capture_options());
    std::vector<CardData> cards;
    for (std::size_t i = 0; i < registrations.size() && i < 4; ++i) {
        const auto &choice = registrations[i].choice;
        std::optional<Color> accent = choice.accent;
        if (!accent && registrations[i].theme)
            accent = registrations[i].theme->colors.accent;
        cards.push_back({choice.preview, choice.name, choice.description, accent});
    }
    // Dotio, i4sim and Evo keep the launcher's stills; Demo's shows a scenario.
    cards[0].still = demo_still(stage, circle, 4, 1);
    return cards;
}

/// Demo's twelve scenarios as cards, in the launcher's order.
std::vector<CardData> scenario_cards(Stage &stage) {
    std::vector<CardData> cards;
    const auto labels = demo::scenario_labels();
    for (std::size_t i = 0; i < labels.size(); ++i)
        cards.push_back({demo_still(stage, i, 5, 2), labels[i],
                         std::string(demo::scenario_summary(demo::scenario_at(i))), std::nullopt});
    return cards;
}

void picture(kinetra::Runtime &runtime, const Image &image, Rect slot) {
    if (!image)
        return;
    const Vec2 pixels{static_cast<float>(image->width()), static_cast<float>(image->height())};
    const Vec2 size = pixels * std::min(slot.size.x / pixels.x, slot.size.y / pixels.y);
    const Vec2 corner = slot.corner + (slot.size - size) / 2;
    runtime.renderer().image(image, runtime.camera.screen_to_world(corner),
                             size / runtime.camera.pixels_per_unit);
}

void centered_text(kinetra::Runtime &runtime, const Theme &theme, TextRole role, std::string_view text,
                   float center_x, float top, float scale, Color color) {
    const float width = kinetra::ui::drawn_text_width(runtime, theme, role, text) * scale;
    kinetra::ui::draw_text(runtime, theme, role, text, {center_x - (width / 2), top}, scale, color);
}

/// The height of a card `width` wide with a 16:9 picture and a name line (and a summary line).
float card_height(float width, bool summary) {
    const float pad = 4 * s;
    return pad + ((width - 2 * pad) * 9 / 16) + (summary ? 46 * s : 20 * s);
}

/// A card: the picture on top, the name under it in the lab's accent; `lit` under the pointer.
void card(kinetra::Runtime &runtime, const Theme &theme, Rect rect, const CardData &data, bool lit,
          bool summary) {
    namespace ui = kinetra::ui;
    auto frame = ui::panel_frame(theme);
    if (lit) {
        frame.border = data.accent.value_or(theme.colors.accent);
        frame.border_width = 2;
        frame.fill = theme.colors.band;
    }
    ui::draw_frame(runtime, rect, frame, s);
    const float pad = 4 * s;
    const Rect slot{rect.corner + Vec2{pad, pad}, {rect.size.x - 2 * pad, (rect.size.x - 2 * pad) * 9 / 16}};
    picture(runtime, data.still, slot);
    if (data.accent)
        ui::draw_frame(runtime, {{slot.left(), slot.bottom()}, {slot.size.x, 1.5f * s}},
                       {.fill = *data.accent}, s);
    const float name_top = slot.bottom() + 6 * s;
    centered_text(runtime, theme, TextRole::heading, data.name, rect.center().x, name_top, s,
                  data.accent.value_or(theme.colors.bright));
    if (summary) {
        auto lines = ui::wrap_text(theme, TextRole::small, data.text, (rect.size.x - 2 * pad) / s);
        for (std::size_t line = 0; line < lines.size() && line < 2; ++line)
            centered_text(runtime, theme, TextRole::small, lines[line], rect.center().x,
                          name_top + (14 + 11 * static_cast<float>(line)) * s, s, theme.colors.dim);
    }
}

/// The text block of an overlay or a side panel: name, wrapped text and a START button.
/// Returns its height; draws nothing when `draw` is false.
float detail_text(kinetra::Runtime &runtime, const Theme &theme, Vec2 corner, float width,
                  const CardData &data, bool draw) {
    namespace ui = kinetra::ui;
    float y = corner.y;
    if (draw)
        ui::draw_text(runtime, theme, TextRole::title, data.name, corner, s * 0.8f,
                      data.accent.value_or(theme.colors.bright));
    y += ui::text_height(theme, TextRole::title) * s * 0.8f + 8 * s;
    const auto lines = ui::wrap_text(theme, TextRole::body, data.text, width / s);
    for (const auto &line : lines) {
        if (draw)
            ui::draw_text(runtime, theme, TextRole::body, line, {corner.x, y}, s);
        y += (ui::text_height(theme, TextRole::body) + 5) * s;
    }
    y += 4 * s;
    const Rect start{{corner.x, y}, {70 * s, 18 * s}};
    if (draw) {
        ui::draw_icon_text_button(runtime, theme, start, Icon::play, "START", s, true);
        ui::draw_text(runtime, theme, TextRole::small, "ENTER, A OR A SECOND TAP",
                      {start.right() + 8 * s, start.top() + 6 * s}, s, theme.colors.dim);
    }
    return y + start.size.y - corner.y;
}

/// The larger overlay over the card at `under`: a bigger picture (the scenario playing, in
/// the build) and the text, centered on the card and kept on screen.
void overlay(kinetra::Runtime &runtime, const Theme &theme, Rect under, const CardData &data, float width,
             Vec2 view) {
    namespace ui = kinetra::ui;
    const float pad = 6 * s;
    const float image_height = (width - 2 * pad) * 9 / 16;
    const float text = detail_text(runtime, theme, {}, width - 2 * pad, data, false);
    const float height = pad + image_height + 6 * s + text + pad;
    Vec2 corner = under.center() - Vec2{width, height} / 2;
    corner.x = std::clamp(corner.x, 32.f, view.x - width - 32);
    corner.y = std::clamp(corner.y, 150.f, view.y - height - 32);
    const Rect rect{corner, {width, height}};
    auto frame = ui::panel_frame(theme);
    frame.border = data.accent.value_or(theme.colors.accent);
    frame.border_width = 2;
    frame.fill.a = 1; // The overlay hides the cards under it: the kit's panels let the world through.
    frame.shadow = {0, 0, 0, 0.7f};
    frame.shadow_blur = 24;
    frame.shadow_offset = {0, 6};
    ui::draw_frame(runtime, rect, frame, s);
    const Rect slot{corner + Vec2{pad, pad}, {width - 2 * pad, image_height}};
    picture(runtime, data.still, slot);
    detail_text(runtime, theme, {corner.x + pad, slot.bottom() + 6 * s}, width - 2 * pad, data, true);
}

/// The top bar: LAUNCHER at the left (or the launcher's name on its first page), the page's
/// title in the middle and EXIT with its cross at the right.
void top_bar(kinetra::Runtime &runtime, const Theme &theme, Vec2 view, std::string_view title,
             std::optional<Color> title_color, bool first_page, bool rule) {
    namespace ui = kinetra::ui;
    const float top = 40, height = 20 * s, margin = 64;
    if (first_page)
        ui::draw_text(runtime, theme, TextRole::title, "KINETRA LAB", {margin, top}, s * 0.9f,
                      theme.colors.accent);
    else
        ui::draw_text_button(runtime, theme, {{margin, top}, {80 * s, height}}, "<  LAUNCHER", s, false);
    if (!first_page)
        centered_text(runtime, theme, TextRole::title, title, view.x / 2, top, s * 0.9f,
                      title_color.value_or(theme.colors.bright));
    ui::draw_icon_text_button(runtime, theme, {{view.x - margin - 60 * s, top}, {60 * s, height}},
                              Icon::close, "EXIT", s, false);
    if (rule)
        ui::draw_frame(runtime, {{margin, top + height + 12 * s}, {view.x - 2 * margin, 0.5f * s}},
                       {.fill = theme.colors.rule}, s);
}

/// The page arrows and the page count under a shelf.
void pager(kinetra::Runtime &runtime, const Theme &theme, Rect shelf, int page, int pages) {
    namespace ui = kinetra::ui;
    const Vec2 arrow{22 * s, 40 * s};
    const float middle = shelf.center().y - arrow.y / 2;
    ui::draw_text_button(runtime, theme, {{shelf.left() - arrow.x - 10 * s, middle}, arrow}, "<", s, false);
    ui::draw_text_button(runtime, theme, {{shelf.right() + 10 * s, middle}, arrow}, ">", s, false);
    const float dot = 4 * s, gap = 4 * s;
    const float row = static_cast<float>(pages) * dot + static_cast<float>(pages - 1) * gap;
    for (int i = 0; i < pages; ++i)
        ui::draw_frame(
            runtime,
            {{shelf.center().x - row / 2 + static_cast<float>(i) * (dot + gap), shelf.bottom() + 12 * s},
             {dot, dot}},
            {.fill = i == page ? theme.colors.accent : theme.colors.border, .radius = 2}, s);
}

/// A grid of `cards` from `corner`, `columns` wide; `lit` is the card under the pointer.
/// Returns the lit card's rectangle.
Rect grid(kinetra::Runtime &runtime, const Theme &theme, const std::vector<CardData> &cards,
          std::size_t first, std::size_t count, Vec2 corner, std::size_t columns, float width, float gap,
          std::size_t lit, bool summary) {
    const float height = card_height(width, summary);
    Rect lit_rect{};
    for (std::size_t i = 0; i < count && first + i < cards.size(); ++i) {
        const std::size_t row = i / columns, column = i % columns;
        const Rect rect{corner + Vec2{static_cast<float>(column) * (width + gap),
                                      static_cast<float>(row) * (height + gap)},
                        {width, height}};
        card(runtime, theme, rect, cards[first + i], first + i == lit, summary);
        if (first + i == lit)
            lit_rect = rect;
    }
    return lit_rect;
}

/// A: all cards at once in a grid; the overlay grows over the card under the pointer.
void layout_a(Stage &stage, bool labs) {
    auto cards = labs ? lab_cards(stage) : scenario_cards(stage);
    const auto big = labs ? cards[1].still : demo_still(stage, doorway, 9, 1);
    auto &runtime = stage.runtime();
    // The launcher draws in Kinetra's default look, whatever session ran last.
    const Theme theme = kinetra::ui::default_theme();
    const Vec2 view = stage.viewport();
    runtime.begin(backdrop);
    top_bar(runtime, theme, view, "DEMO", cards.front().accent, labs, false);
    const std::size_t lit = labs ? 1 : doorway;
    const std::size_t columns = 4;
    const float width = labs ? 400 : 370, gap = labs ? 32 : 28;
    const float total = static_cast<float>(columns) * width + static_cast<float>(columns - 1) * gap;
    const float top = labs ? 380 : 160;
    const Rect under = grid(runtime, theme, cards, 0, cards.size(), {(view.x - total) / 2, top}, columns,
                            width, gap, lit, false);
    CardData shown = cards[lit];
    shown.still = big;
    overlay(runtime, theme, under, shown, 680, view);
    runtime.end();
    stage.write_frame();
}

/// B: a shelf of four large cards with their summary, pages with < and >; the overlay grows
/// over the card under the pointer.
void layout_b(Stage &stage, bool labs) {
    auto cards = labs ? lab_cards(stage) : scenario_cards(stage);
    const auto big = labs ? cards[1].still : demo_still(stage, maze, 9, 1);
    auto &runtime = stage.runtime();
    // The launcher draws in Kinetra's default look, whatever session ran last.
    const Theme theme = kinetra::ui::default_theme();
    const Vec2 view = stage.viewport();
    runtime.begin(backdrop);
    top_bar(runtime, theme, view, "DEMO", cards.front().accent, labs, true);
    const std::size_t lit = labs ? 1 : maze;
    const float width = 400, gap = 28;
    const float total = 4 * width + 3 * gap;
    const float height = card_height(width, true);
    const Rect shelf{{(view.x - total) / 2, (view.y - height) / 2 + 30}, {total, height}};
    const Rect under = grid(runtime, theme, cards, 0, 4, shelf.corner, 4, width, gap, lit, true);
    if (!labs)
        pager(runtime, theme, shelf, 0, 3);
    CardData shown = cards[lit];
    shown.still = big;
    overlay(runtime, theme, under, shown, 640, view);
    runtime.end();
    stage.write_frame();
}

/// C: smaller cards in a grid at the left and the overlay as a fixed panel at the right, where
/// the launcher's preview is today; the pointer or the focus picks what it shows.
void layout_c(Stage &stage, bool labs) {
    namespace ui = kinetra::ui;
    auto cards = labs ? lab_cards(stage) : scenario_cards(stage);
    const auto big = labs ? cards[1].still : demo_still(stage, doorway, 9, 1);
    auto &runtime = stage.runtime();
    // The launcher draws in Kinetra's default look, whatever session ran last.
    const Theme theme = kinetra::ui::default_theme();
    const Vec2 view = stage.viewport();
    runtime.begin(backdrop);
    top_bar(runtime, theme, view, "DEMO", cards.front().accent, labs, true);
    const std::size_t lit = labs ? 1 : doorway;
    const std::size_t columns = labs ? 2 : 4;
    const float width = labs ? 420 : 240, gap = 24;
    const float panel_width = 680;
    const float grid_width = static_cast<float>(columns) * width + static_cast<float>(columns - 1) * gap;
    const float left = (view.x - grid_width - 48 - panel_width) / 2;
    const float top = 200;
    grid(runtime, theme, cards, 0, cards.size(), {left, top}, columns, width, gap, lit, false);
    CardData shown = cards[lit];
    shown.still = big;
    const float pad = 8 * s;
    const float image_height = (panel_width - 2 * pad) * 9 / 16;
    const float text = detail_text(runtime, theme, {}, panel_width - 2 * pad, shown, false);
    const Rect panel{{left + grid_width + 48, top}, {panel_width, pad + image_height + 6 * s + text + pad}};
    ui::draw_frame(runtime, panel, ui::panel_frame(theme), s);
    const Rect slot{panel.corner + Vec2{pad, pad}, {panel_width - 2 * pad, image_height}};
    picture(runtime, shown.still, slot);
    detail_text(runtime, theme, {panel.left() + pad, slot.bottom() + 6 * s}, panel_width - 2 * pad, shown,
                true);
    runtime.end();
    stage.write_frame();
}
void cards_a_labs(Stage &stage) {
    layout_a(stage, true);
}
void cards_a_demo(Stage &stage) {
    layout_a(stage, false);
}
void cards_b_labs(Stage &stage) {
    layout_b(stage, true);
}
void cards_b_demo(Stage &stage) {
    layout_b(stage, false);
}
void cards_c_labs(Stage &stage) {
    layout_c(stage, true);
}
void cards_c_demo(Stage &stage) {
    layout_c(stage, false);
}
} // namespace

std::vector<Scene> launcher_card_scenes() {
    return {{"launcher-cards-a-labs", SceneKind::screenshot, 1920, 1080, cards_a_labs, Gallery::style},
            {"launcher-cards-a-demo", SceneKind::screenshot, 1920, 1080, cards_a_demo, Gallery::style},
            {"launcher-cards-b-labs", SceneKind::screenshot, 1920, 1080, cards_b_labs, Gallery::style},
            {"launcher-cards-b-demo", SceneKind::screenshot, 1920, 1080, cards_b_demo, Gallery::style},
            {"launcher-cards-c-labs", SceneKind::screenshot, 1920, 1080, cards_c_labs, Gallery::style},
            {"launcher-cards-c-demo", SceneKind::screenshot, 1920, 1080, cards_c_demo, Gallery::style}};
}
} // namespace capture
