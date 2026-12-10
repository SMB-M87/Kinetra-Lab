#include "capture/scenes/style.h"
#include "capture/stage.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <cstddef>
#include <string>

namespace capture {
namespace {
using kinetra::Color;
using kinetra::Vec2;
using kinetra::ui::Rect;
using kinetra::ui::Theme;

/// Screen pixels per panel pixel in the mockups: the kit at a 1080p window.
constexpr float style_scale = 3;
/// The world behind the panels, the same in every look so only the kit differs.
constexpr Color style_world{0.035f, 0.045f, 0.07f, 1};

/// Sets the text styles from the palette: body, small, heading and title at these sizes.
void set_text(Theme &theme, float body, float small, float heading, float title) {
    const auto &c = theme.colors;
    const std::array<kinetra::ui::TextStyle, kinetra::ui::text_role_count> styles{
        {{body, c.text}, {small, c.dim}, {heading, c.bright}, {title, c.bright}}};
    std::ranges::copy(styles, theme.text.begin());
}

/// Calm: the kit's slate blue, slightly rounded, a soft shadow.
Theme calm_theme() {
    Theme theme = kinetra::ui::default_theme();
    theme.colors = {
        .surface = {0.067f, 0.082f, 0.118f, 0.96f},
        .title_bar = {0.094f, 0.114f, 0.161f},
        .border = {0.165f, 0.204f, 0.275f},
        .rule = {0.118f, 0.145f, 0.196f},
        .band = {0.122f, 0.180f, 0.263f},
        .section = {0.082f, 0.102f, 0.145f},
        .text = {0.80f, 0.84f, 0.90f},
        .bright = {0.95f, 0.97f, 1},
        .dim = {0.50f, 0.56f, 0.64f},
        .accent = {0.42f, 0.66f, 0.92f},
        .value = {0.62f, 0.80f, 0.95f},
        .on = {0.45f, 0.80f, 0.62f},
        .button = {0.102f, 0.129f, 0.180f},
        .warning = theme.colors.warning,
        .danger = theme.colors.danger,
        .categories = theme.colors.categories,
    };
    auto &m = theme.metrics;
    m.corner_radius = 3;
    m.border_width = 1;
    m.padding = 7;
    m.gap = 4;
    m.row_height = 15;
    m.shadow = {0, 0, 0, 0.45f};
    m.shadow_offset = {0, 2};
    m.shadow_blur = 8;
    set_text(theme, 1, 0.85f, 1.1f, 2);
    return theme;
}

/// Soft: cartoony in cream and pastels, round corners and a wide soft shadow.
Theme soft_theme() {
    Theme theme = kinetra::ui::default_theme();
    theme.colors = {
        .surface = {0.99f, 0.96f, 0.90f},
        .title_bar = {1.00f, 0.82f, 0.66f},
        .border = {0.86f, 0.74f, 0.60f},
        .rule = {0.93f, 0.86f, 0.76f},
        .band = {1.00f, 0.90f, 0.80f},
        .section = {0.97f, 0.91f, 0.82f},
        .text = {0.33f, 0.24f, 0.20f},
        .bright = {0.24f, 0.16f, 0.13f},
        .dim = {0.62f, 0.52f, 0.46f},
        .accent = {0.95f, 0.47f, 0.40f},
        .value = {0.40f, 0.68f, 0.86f},
        .on = {0.45f, 0.78f, 0.52f},
        .button = {0.96f, 0.90f, 0.82f},
        .warning = theme.colors.warning,
        .danger = theme.colors.danger,
        .categories = theme.colors.categories,
    };
    auto &m = theme.metrics;
    m.corner_radius = 9;
    m.border_width = 2;
    m.padding = 8;
    m.gap = 5;
    m.row_height = 17;
    m.shadow = {0, 0, 0, 0.35f};
    m.shadow_offset = {0, 4};
    m.shadow_blur = 12;
    set_text(theme, 1.1f, 0.9f, 1.3f, 2.4f);
    return theme;
}

/// Bold: cartoony with saturated colors, thick dark outlines and a hard offset shadow.
Theme bold_theme() {
    Theme theme = kinetra::ui::default_theme();
    theme.colors = {
        .surface = {0.20f, 0.13f, 0.36f},
        .title_bar = {0.40f, 0.20f, 0.65f},
        .border = {0.04f, 0.02f, 0.08f},
        .rule = {0.30f, 0.21f, 0.48f},
        .band = {0.45f, 0.30f, 0.72f},
        .section = {0.26f, 0.17f, 0.45f},
        .text = {0.96f, 0.94f, 1},
        .bright = {1, 1, 1},
        .dim = {0.72f, 0.66f, 0.85f},
        .accent = {1.00f, 0.80f, 0.10f},
        .value = {0.20f, 0.90f, 0.95f},
        .on = {0.55f, 0.95f, 0.25f},
        .button = {0.32f, 0.21f, 0.55f},
        .warning = theme.colors.warning,
        .danger = theme.colors.danger,
        .categories = theme.colors.categories,
    };
    auto &m = theme.metrics;
    m.corner_radius = 6;
    m.border_width = 3;
    m.padding = 8;
    m.gap = 5;
    m.row_height = 17;
    m.shadow = {0.02f, 0.01f, 0.05f, 1};
    m.shadow_offset = {4, 4};
    m.shadow_blur = 0;
    set_text(theme, 1.15f, 0.9f, 1.35f, 2.5f);
    return theme;
}

/// A few agents of Demo's Doorway, drawn in the world behind the panels, with the theme's
/// legend colors so the legend explains them.
struct Agent {
    Vec2 position;
    std::size_t category;
};
constexpr Agent style_agents[]{
    {{-6, 6}, 0},  {{-3, 9}, 0},  {{-8, 1}, 0}, {{-1, 3}, 0},  {{-4, -2}, 0},
    {{-9, -6}, 0}, {{-2, -8}, 0}, {{5, 4}, 1},  {{9, 7}, 1},   {{7, -3}, 1},
    {{12, 1}, 1},  {{4, -7}, 1},  {{1, -4}, 2}, {{13, -6}, 2}, {{-10, 9}, 2},
};
constexpr float style_agent_radius = 0.9f;

/// Draws the mockup screen of `theme`: the world, Learn/Play/Build, a lab's panel with a list,
/// sliders, a text field and a button, an explain card, a legend, two named bars and tags.
void draw_mockup(Stage &stage, const Theme &theme) {
    namespace ui = kinetra::ui;
    auto &runtime = stage.runtime();
    const Vec2 view = stage.viewport();
    auto &camera = runtime.camera;
    camera.position = {2, 0};
    camera.pixels_per_unit = 24;

    const float s = style_scale;
    const float row = theme.metrics.row_height * s;
    const float gap = theme.metrics.gap * s;
    const Rect learn{{view.x / 2 - 330, 32}, {200, row + gap}};
    const Rect play{{view.x / 2 - 100, 32}, {200, row + gap}};
    const Rect build{{view.x / 2 + 130, 32}, {200, row + gap}};

    kinetra::SyntheticInput device;
    device.move_to(learn.center() + Vec2{30, 4}); // The pointer rests on LEARN: its lit look.
    const auto input = device.next_frame();
    ui::FrameState state;
    runtime.begin(style_world);

    // The world: a wall with a doorway, and the agents passing it.
    auto &renderer = runtime.renderer();
    const Color wall{0.20f, 0.24f, 0.32f};
    renderer.box({2, 9}, {0.6f, 6}, 0, wall);
    renderer.box({2, -9}, {0.6f, 6}, 0, wall);
    for (const auto &agent : style_agents)
        renderer.circle(agent.position, style_agent_radius, theme.colors.categories[agent.category]);

    ui::Frame frame(input, theme, s, state, &runtime);
    ui::button(frame, learn, "LEARN", "lab.learn");
    ui::button(frame, play, "PLAY", "lab.play");
    ui::button(frame, build, "BUILD", "lab.build");

    // The lab's panel.
    // Its height fits what it holds: the list's six rows, six rows of controls, the button's
    // extra gap and the gaps between them, plus the panel's own title and padding, which a
    // panel drawn nowhere measures.
    ui::FrameState probe_state;
    ui::Frame probe(input, theme, s, probe_state);
    const Rect probe_rect{{0, 0}, {560, 1000}};
    const float chrome = probe_rect.size.y - ui::panel(probe, probe_rect, "DEMO", "demo.panel").size.y;
    const Rect panel{{48, 140}, {560, chrome + (12 * row) + (7 * gap)}};
    const Rect content = ui::panel(frame, panel, "DEMO", "demo.panel");
    float y = content.top();
    const auto next = [&](float height) {
        const Rect rect{{content.left(), y}, {content.size.x, height}};
        y += height + gap;
        return rect;
    };
    const std::string scenarios[]{"GRAVITY", "MAZE", "DOORWAY", "CORRIDOR", "CROSSING", "CIRCLE"};
    ui::ListState list;
    list.selected = 2;
    ui::list(frame, next(row * 6), scenarios, list, "demo.scenarios");
    float speed = 1.5f, agents = 120;
    ui::slider(frame, next(row), "SPEED", speed, {0.25f, 4, 0.25f}, "demo.speed");
    ui::slider(frame, next(row), "AGENTS", agents, {10, 400, 10}, "demo.agents");
    ui::TextFieldState seed{.text = "42", .caret = 2};
    ui::text_field(frame, next(row), "SEED", seed, "demo.seed");
    ui::button(frame, next(row + gap), "RUN", "demo.run");
    ui::named_bar(frame, next(row), "ALIVE", 112, 120, "agents", theme.colors.categories[0], "demo.alive");
    ui::named_bar(frame, next(row), "THROUGH", 37, 120, "agents", theme.colors.categories[1], "demo.through");

    // The explain card and the legend.
    const float card_width = 560;
    const std::string_view title = "DOORWAY";
    const std::string_view body =
        "Two groups meet at a narrow door.\n"
        "Why: each agent steers around the others, so they take turns without being told.\n"
        "Try this: raise AGENTS and watch the queue form.";
    const Rect card{{view.x - card_width - 48, 140},
                    {card_width, ui::card_height(frame, card_width, title, body)}};
    ui::card(frame, card, title, body, "demo.doorway");
    ui::LegendRow rows[]{
        {theme.colors.categories[0], "LEFT GROUP", "demo.left", true, ""},
        {theme.colors.categories[1], "RIGHT GROUP", "demo.right", true, ""},
        {theme.colors.categories[2], "WANDERERS", "demo.wanderers", true, ""},
        {theme.colors.categories[3], "PATHS", "demo.paths", false, "no routes"},
    };
    ui::LegendState legend;
    const float legend_top = card.bottom() + 3 * gap;
    ui::legend(frame, {{card.left(), legend_top}, {card_width, ui::legend_height(frame, 4, legend)}},
               "LEGEND", rows, legend, "demo.legend");

    ui::tag(frame, camera, style_agents[12].position, style_agent_radius, "WANDERER",
            theme.colors.categories[2], "demo.wanderer");
    ui::tag(frame, camera, style_agents[3].position, style_agent_radius, "WAITING", theme.colors.warning,
            "demo.waiting");
    runtime.end();
    stage.write_frame();
}

template <std::size_t look> void style_mockup(Stage &stage) {
    draw_mockup(stage, style_looks()[look].theme);
}
} // namespace

std::array<StyleLook, 3> style_looks() {
    return {{{"style-calm", calm_theme()}, {"style-soft", soft_theme()}, {"style-bold", bold_theme()}}};
}

std::vector<Scene> style_scenes() {
    const auto looks = style_looks();
    return {
        {looks[0].scene, SceneKind::screenshot, 1920, 1080, style_mockup<0>, Gallery::style},
        {looks[1].scene, SceneKind::screenshot, 1920, 1080, style_mockup<1>, Gallery::style},
        {looks[2].scene, SceneKind::screenshot, 1920, 1080, style_mockup<2>, Gallery::style},
    };
}
} // namespace capture
