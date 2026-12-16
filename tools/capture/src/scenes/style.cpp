#include "capture/scenes/style.h"
#include "capture/stage.h"
#include "demo/application.h"
#include "demo/scenario.h"
#include "dotio/ai/state.h"
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/color_vision.h>
#include <kinetra/view/synthetic_input.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace capture {
namespace {
using kinetra::Color;
using kinetra::Vec2;
using kinetra::ui::Rect;
using kinetra::ui::Theme;

/// Screen pixels per panel pixel in the mockup: the kit at a 1080p window.
constexpr float style_scale = 3;
/// The world behind the panels.
constexpr Color style_world{0.035f, 0.045f, 0.07f, 1};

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

void style_calm(Stage &stage) {
    draw_mockup(stage, calm_theme());
}

/// The mockup of the second cue for Dotio's enemy states (SMB-M87/Kinetra-Lab#501, decision
/// D2): three rows of the five states in their palette, on Dotio's black floor between its
/// walls: (a) the palette alone, (b) with a glyph inside, (c) with an outline pattern around.
namespace enemy_cues {
/// Screen pixels per world unit: Dotio's closest zoom.
constexpr float zoom = 50;
/// An enemy's radius in world units: Dotio's 20 legacy pixels.
constexpr float radius = 0.8f;
/// The glyphs' ink: the floor's black, so a glyph reads as a hole in the body.
constexpr Color ink{0, 0, 0, 1};
/// The outlines' color: the theme's text, light on the black floor.
const Color outline = kinetra::ui::default_theme().colors.text;
/// A wall tile of Dotio's gradient.
constexpr Color wall{0.36f, 0.42f, 0.50f};
constexpr std::array<std::string_view, 5> labels{"WANDER", "PURSUE", "ATTACK", "RECOVER", "KAMIKAZE"};
constexpr float pi = 3.14159265f;

/// A line `width` screen pixels wide.
void stroke(kinetra::Runtime &runtime, Vec2 from, Vec2 to, float pixels, Color color) {
    runtime.renderer().line(from, to, pixels / zoom, color);
}

/// State `state`'s glyph inside an enemy at `center`: a wave (wander), a chevron (pursue), a
/// cross (attack), a plus (recover), an exclamation mark (kamikaze).
void glyph(kinetra::Runtime &runtime, std::size_t state, Vec2 center) {
    const float g = radius * 0.45f, w = 7;
    const auto line = [&](Vec2 a, Vec2 b) { stroke(runtime, center + a * g, center + b * g, w, ink); };
    switch (state) {
    case 0:
        line({-1, 0}, {-0.5f, 0.45f});
        line({-0.5f, 0.45f}, {0, 0});
        line({0, 0}, {0.5f, -0.45f});
        line({0.5f, -0.45f}, {1, 0});
        break;
    case 1:
        line({-0.5f, 0.8f}, {0.4f, 0});
        line({0.4f, 0}, {-0.5f, -0.8f});
        break;
    case 2:
        line({-0.7f, -0.7f}, {0.7f, 0.7f});
        line({-0.7f, 0.7f}, {0.7f, -0.7f});
        break;
    case 3:
        line({-0.85f, 0}, {0.85f, 0});
        line({0, -0.85f}, {0, 0.85f});
        break;
    default:
        line({0, 0.9f}, {0, -0.2f});
        runtime.renderer().circle(center + Vec2{0, -0.72f} * g, 0.16f * g, ink);
        break;
    }
}

/// A ring around `center` of `pieces` arcs that cover `share` of it; one piece and share 1
/// is a solid ring.
void ring(kinetra::Runtime &runtime, Vec2 center, float at, int pieces, float share) {
    constexpr int steps = 64;
    for (int i = 0; i < steps; ++i) {
        const int per_piece = steps / pieces;
        const float piece = static_cast<float>(i % per_piece) / static_cast<float>(per_piece);
        if (piece >= share)
            continue;
        const float a = 2 * pi * static_cast<float>(i) / steps,
                    b = 2 * pi * static_cast<float>(i + 1) / steps;
        stroke(runtime, center + Vec2{std::cos(a), std::sin(a)} * at,
               center + Vec2{std::cos(b), std::sin(b)} * at, 4, outline);
    }
}

/// State `state`'s outline around an enemy at `center`: none (wander), dashed (pursue),
/// solid (attack), dotted (recover), double (kamikaze).
void outline_of(kinetra::Runtime &runtime, std::size_t state, Vec2 center) {
    const float at = radius * 1.3f;
    switch (state) {
    case 0:
        break;
    case 1:
        ring(runtime, center, at, 8, 0.6f);
        break;
    case 2:
        ring(runtime, center, at, 1, 1);
        break;
    case 3:
        ring(runtime, center, at, 32, 0.5f);
        break;
    default:
        ring(runtime, center, at, 1, 1);
        ring(runtime, center, at + 0.25f, 1, 1);
        break;
    }
}
} // namespace enemy_cues

void dotio_enemy_states(Stage &stage) {
    namespace cues = enemy_cues;
    auto &runtime = stage.runtime();
    const Vec2 view = stage.viewport();
    const Theme theme = kinetra::ui::default_theme();
    runtime.camera.position = {0, 0};
    runtime.camera.pixels_per_unit = cues::zoom;
    runtime.begin({0, 0, 0});
    // Walls above, between and below the rows, as in a Dotio corridor.
    const float half_width = view.x / cues::zoom / 2, row_height = 6;
    for (int wall = 0; wall < 4; ++wall)
        runtime.renderer().box({0, (1.5f - static_cast<float>(wall)) * row_height + 0.5f}, {half_width, 0.5f},
                               0, cues::wall);
    constexpr std::array<std::string_view, 3> rows{"(A) PALETTE ALONE", "(B) PALETTE + GLYPH",
                                                   "(C) PALETTE + OUTLINE"};
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const float y = (1 - static_cast<float>(row)) * row_height - 0.5f;
        kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::heading, rows[row],
                               runtime.camera.world_to_screen({-half_width + 0.6f, y + 1.9f}), 3);
        for (std::size_t state = 0; state < dotio::state_color::all.size(); ++state) {
            const Vec2 center{(static_cast<float>(state) - 1.5f) * 5.5f, y - 0.2f};
            if (row == 2)
                cues::outline_of(runtime, state, center);
            runtime.renderer().circle(center, cues::radius, dotio::state_color::all[state]);
            if (row == 1)
                cues::glyph(runtime, state, center);
            const Vec2 label = runtime.camera.world_to_screen(center + Vec2{-1.6f, -1.5f});
            kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::small, cues::labels[state], label,
                                   3);
        }
    }
    runtime.end();
    stage.write_frame();
}
} // namespace

Theme calm_theme() {
    return kinetra::ui::default_theme();
}

/// Clip frames the pointer rests on each thing explain mode shows in demo_explain: two seconds,
/// time for the card to come up after explain_delay and to be read.
constexpr int explain_rest_frames = 30;

/// Explain mode in Doorway, for the release video: `?` turns it on and starts the tour, whose
/// first step outlines VELOCITY in the debug menu; then the pointer rests on an agent, on the
/// SETTINGS button, on the statistics line and on `?` itself, and each shows its card.
void demo_explain(Stage &stage) {
    stage.start(launcher::Variant::demo, static_cast<std::size_t>(demo::Scenario::doorway));
    stage.wait(1.0);
    stage.toggle_debug_menu();
    // The `?` button of Demo's session, right of the toolbar's time controls.
    const kinetra::Vec2 help{kinetra::SettingsOverlay::time_controls_right + 12, 12};
    stage.click(help);
    const auto &scene = stage.demo().simulation();
    const auto &camera = stage.runtime().camera;
    std::optional<kinetra::BodyHandle> nearest;
    for (const auto &agent : scene.population().agents())
        if (agent.active() &&
            (!nearest || length(scene.bodies().world().body(agent.body()).position - camera.position) <
                             length(scene.bodies().world().body(*nearest).position - camera.position)))
            nearest = agent.body();
    if (!nearest)
        throw std::runtime_error("Scene demo-explain-clip found no awake agent");
    const kinetra::BodyHandle agent = *nearest;
    stage.record(4 * explain_rest_frames, [&](int frame) {
        switch (frame / explain_rest_frames) {
        case 0:
            stage.aim(camera.world_to_screen(scene.bodies().world().body(agent).position));
            break;
        case 1:
            stage.aim({36, 12});
            break;
        case 2:
            stage.aim({40, stage.viewport().y - 15});
            break;
        default:
            stage.aim(help);
        }
    });
}

/// Where the session's last frame showed an element or body whose card starts with `card`: the
/// first one no panel or card covers, on screen. Throws std::runtime_error when it showed none.
kinetra::Vec2 explained_at(Stage &stage, std::string_view card) {
    const auto &registry = stage.explained();
    const auto covered = [&registry](kinetra::Vec2 point, const kinetra::ui::ExplainEntry &self) {
        for (const auto &entry : registry.entries())
            if (&entry != &self && !entry.world && entry.rect.contains(point))
                return true;
        return false;
    };
    for (const auto &entry : registry.entries()) {
        if (!entry.card.starts_with(card))
            continue;
        kinetra::Vec2 point = entry.rect.center();
        if (entry.world) {
            kinetra::Vec2 sum{};
            const auto core = registry.core(entry);
            for (const auto each : core)
                sum = sum + each;
            point = stage.runtime().camera.world_to_screen(sum / static_cast<float>(core.size()));
        }
        const auto viewport = stage.viewport();
        if (!covered(point, entry) && point.x >= 0 && point.y >= 0 && point.x < viewport.x &&
            point.y < viewport.y)
            return point;
    }
    throw std::runtime_error("The scene shows no uncovered " + std::string(card));
}

/// Explain mode on i4sim's 3840x2400 floor, for the release video: the floor runs, `?` turns
/// explain mode on and starts the tour, whose first step outlines the floor; then the pointer
/// rests on a mover, on a producer and on `?` itself, and each shows its card. The step's card
/// lies over the HUD below the floor, so the clip leaves the counters out.
void i4sim_explain(Stage &stage) {
    stage.start_i4sim("3840x2400.json");
    stage.press(kinetra::Key::space);
    stage.wait(2.0);
    const kinetra::Vec2 help{kinetra::SettingsOverlay::time_controls_right + 12, 12};
    stage.click(help);
    stage.record(3 * explain_rest_frames, [&](int frame) {
        switch (frame / explain_rest_frames) {
        case 0:
            stage.aim(explained_at(stage, "i4sim.object.mover"));
            break;
        case 1:
            stage.aim(explained_at(stage, "i4sim.object.producer"));
            break;
        default:
            stage.aim(help);
        }
    });
}

/// Explain mode in a Dotio game, for the release video: enemies close in, the debug shortcut
/// switches Debug Mode on, and `?` turns explain mode on and starts the tour, which pauses the
/// game and whose first step switches AI STATES on (a tour step never switches Debug Mode on
/// itself, #935); then the pointer rests on an enemy, on the HEALTH bar and on `?` itself, and each shows
/// its card.
void dotio_explain(Stage &stage) {
    stage.start_dotio();
    // The camera finds the player first; then until an enemy has come into view right of where
    // the tour opens the debug menu: spawns stay out of view, then wander in.
    stage.wait(2.0);
    const auto enemy_in_view = [&stage] {
        const auto viewport = stage.viewport();
        for (const auto &entry : stage.explained().entries())
            if (entry.world && entry.card.starts_with("dotio.state.")) {
                const auto core = stage.explained().core(entry);
                const auto point = stage.runtime().camera.world_to_screen(core.front());
                if (point.x > viewport.x * 0.4f && point.y > 40 && point.x < viewport.x - 40 &&
                    point.y < viewport.y - 120)
                    return true;
            }
        return false;
    };
    for (int second = 0; second < 120 && !enemy_in_view(); ++second)
        stage.wait(1.0);
    stage.toggle_debug_menu();
    const kinetra::Vec2 help{kinetra::SettingsOverlay::time_controls_right + 12, 12};
    stage.click(help);
    // A frame of the paused world, so the step's open menu is registered.
    stage.wait(0.1);
    const auto enemy = explained_at(stage, "dotio.state.");
    const auto health = explained_at(stage, "dotio.hud.health");
    stage.record(3 * explain_rest_frames, [&](int frame) {
        switch (frame / explain_rest_frames) {
        case 0:
            stage.aim(enemy);
            break;
        case 1:
            stage.aim(health);
            break;
        default:
            stage.aim(help);
        }
    });
}

/// Explain mode on Evo's brain panel (#643): `?` turns explain mode on and starts the tour,
/// which Skip ends; a click follows a grazer, and the pointer rests on the panel's NB rows,
/// whose card shows beside it.
void evo_explain_brain(Stage &stage) {
    stage.start(launcher::Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::meadow_with_hunters));
    stage.wait(5.0);
    const kinetra::Vec2 help{kinetra::SettingsOverlay::time_controls_right + 12, 12};
    stage.click(help);
    stage.wait(0.2);
    // The tour's last button on its first step, the habitat's card, is Skip.
    std::optional<kinetra::Vec2> skip;
    for (const auto &entry : stage.explained().entries())
        if (!entry.world && entry.card == "evo.habitat.meadow_with_hunters")
            skip = entry.rect.center();
    if (!skip)
        throw std::runtime_error("Scene evo-explain-brain found no tour to skip");
    stage.click(*skip);
    stage.wait(0.2);
    stage.click(explained_at(stage, "evo.object.grazer"));
    stage.wait(1.0);
    // The panel lies under its rows, so explained_at() would call the rows covered.
    std::optional<kinetra::Vec2> rows;
    for (const auto &entry : stage.explained().entries())
        if (!entry.world && entry.card == "evo.brain.neighbors")
            rows = entry.rect.center();
    if (!rows)
        throw std::runtime_error("Scene evo-explain-brain followed no creature");
    stage.aim(*rows);
    stage.wait(kinetra::ui::explain_delay + 0.6);
    stage.shot();
}

/// The centers of the screen elements the tour's step on `card` registered: Next is the one
/// before last, Skip the last.
std::vector<kinetra::Vec2> tour_buttons(Stage &stage, std::string_view card) {
    std::vector<kinetra::Vec2> step;
    for (const auto &entry : stage.explained().entries())
        if (!entry.world && entry.card == card)
            step.push_back(entry.rect.center());
    if (step.size() < 2)
        throw std::runtime_error("Scene evo-explain-camp found no tour step on " + std::string(card));
    return step;
}

/// Explain mode on a camp of Evo's open world (#643): `?` starts the tour, whose Next buttons
/// lead to the step that brings the oldest camp into view, which Skip ends; the view zooms in,
/// the world pauses, and the pointer rests on the middle of the camp nearest the window's,
/// whose card shows beside it.
void evo_explain_camp(Stage &stage) {
    stage.start(launcher::Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::open_world));
    stage.wait(2.0);
    const kinetra::Vec2 help{kinetra::SettingsOverlay::time_controls_right + 12, 12};
    stage.click(help);
    stage.wait(0.2);
    for (const std::string_view card : {"evo.habitat.open_world", "evo.hud.census", "evo.hand.food"}) {
        const auto step = tour_buttons(stage, card);
        stage.click(step[step.size() - 2]);
        stage.wait(0.2);
    }
    stage.click(tour_buttons(stage, "evo.camp.ground").back());
    stage.wait(0.2);
    stage.point_at(stage.viewport() * 0.5f);
    for (int notch = 0; notch < 6; ++notch)
        stage.scroll(1);
    stage.wait(0.2);
    // Paused, so no creature walks under the pointer while the card waits to show.
    stage.press(kinetra::Key::space);
    // The camp nearest the middle of the window: the one the tour brought into view.
    const auto middle = stage.viewport() * 0.5f;
    std::optional<kinetra::Vec2> camp;
    for (const auto &entry : stage.explained().entries())
        if (entry.world && entry.card == "evo.camp.ground") {
            const auto at = stage.runtime().camera.world_to_screen(stage.explained().core(entry).front());
            if (!camp || kinetra::distance(at, middle) < kinetra::distance(*camp, middle))
                camp = at;
        }
    if (!camp)
        throw std::runtime_error("Scene evo-explain-camp shows no camp");
    stage.aim(*camp);
    stage.wait(kinetra::ui::explain_delay + 0.6);
    stage.shot();
}

/// The mockups of a look per lab (SMB-M87/Kinetra-Lab#482): Calm with each lab's accent. Three
/// accent sets, each on one screen with the launcher's tiles and the four labs' panels, and one
/// screen of the extras a lab could take beyond its accent.
namespace {
namespace lab_looks {
/// The labs in the launcher's order.
constexpr std::array<std::string_view, 4> labs{"DEMO", "DOTIO", "I4SIM", "EVO"};
/// A candidate accent per lab, in the order of `labs`.
struct AccentSet {
    std::string_view name;
    std::array<Color, 4> accents;
};
constexpr AccentSet sets[]{
    {"SET A: LEGEND HUES (OKABE-ITO)",
     {{{0.42f, 0.66f, 0.92f}, {0.80f, 0.47f, 0.65f}, {0.90f, 0.62f, 0.00f}, {0.00f, 0.62f, 0.45f}}}},
    {"SET B: SOFT",
     {{{0.42f, 0.66f, 0.92f}, {0.88f, 0.52f, 0.63f}, {0.89f, 0.71f, 0.41f}, {0.41f, 0.87f, 0.72f}}}},
    {"SET C: BOLD",
     {{{0.42f, 0.66f, 0.92f}, {1.00f, 0.35f, 0.60f}, {0.98f, 0.85f, 0.15f}, {0.25f, 0.88f, 0.60f}}}},
};

/// `from` moved `share` of the way to `to`, alpha kept: a mockup's tint, not a lab's code.
Color tint(Color from, Color to, float share) {
    return {from.r + ((to.r - from.r) * share), from.g + ((to.g - from.g) * share),
            from.b + ((to.b - from.b) * share), from.a};
}

/// Calm with `accent`: the accent on lit controls, and the band under the pointer tinted toward
/// it so a lit row is the lab's color instead of Calm's blue.
Theme with_accent(Color accent) {
    Theme theme = kinetra::ui::default_theme();
    theme.colors.accent = accent;
    theme.colors.band = tint(theme.colors.surface, accent, 0.22f);
    theme.colors.band.a = 1;
    return theme;
}

/// i4sim's tight extra: square corners, no shadow, shorter rows and less padding.
Theme tight(Theme theme) {
    theme.metrics.corner_radius = 0;
    theme.metrics.shadow = {0, 0, 0, 0};
    theme.metrics.row_height = 13;
    theme.metrics.padding = 5;
    theme.metrics.gap = 3;
    return theme;
}

/// Dotio's playful extra: the 5x7 pixel font for all its text.
Theme pixel(Theme theme) {
    theme.font = kinetra::ui::FontStyle::pixel;
    return theme;
}

constexpr float scale = 2.5f;

/// One lab's panel in `theme` at `corner`: a list with its third row chosen, a slider, a lit
/// RUN button under the pointer and a named bar. Its own frame, so each panel has its pointer.
void lab_panel(kinetra::Runtime &runtime, const Theme &theme, std::string_view name, Vec2 corner,
               float width) {
    namespace ui = kinetra::ui;
    const float row = theme.metrics.row_height * scale;
    const float gap = theme.metrics.gap * scale;
    ui::FrameState probe_state;
    kinetra::SyntheticInput idle;
    const auto idle_input = idle.next_frame();
    ui::Frame probe(idle_input, theme, scale, probe_state);
    const Rect probe_rect{{0, 0}, {width, 1000}};
    const float chrome = probe_rect.size.y - ui::panel(probe, probe_rect, name, "mock.panel").size.y;
    const Rect panel{corner, {width, chrome + (7 * row) + (4 * gap)}};
    // The pointer rests on RUN, the fourth control: its lit look in the lab's accent.
    const float run_y = panel.top() + (chrome - theme.metrics.padding * scale) + (5 * row) + (2 * gap);
    kinetra::SyntheticInput device;
    device.move_to({corner.x + (width / 2), run_y + (row / 2) + gap});
    const auto input = device.next_frame();
    ui::FrameState state;
    ui::Frame frame(input, theme, scale, state, &runtime);
    const Rect content = ui::panel(frame, panel, name, "mock.panel");
    float y = content.top();
    const auto next = [&](float height) {
        const Rect rect{{content.left(), y}, {content.size.x, height}};
        y += height + gap;
        return rect;
    };
    const std::string items[]{"FIRST", "SECOND", "CHOSEN", "FOURTH"};
    ui::ListState list;
    list.selected = 2;
    ui::list(frame, next(row * 4), items, list, "mock.list");
    float speed = 2.5f;
    ui::slider(frame, next(row), "SPEED", speed, {0.25f, 4, 0.25f}, "mock.speed");
    ui::button(frame, next(row + gap), "RUN", "mock.run");
    ui::named_bar(frame, next(row), "SCORE", 70, 100, "", theme.colors.accent, "mock.score");
}

/// The launcher's main list as tiles, each in Calm with its lab's accent: a stripe and the name
/// in the accent; the highlighted tile (DOTIO) also lit as the launcher's band.
void launcher_tiles(kinetra::Runtime &runtime, const std::array<Theme, 4> &themes, Vec2 corner, float width) {
    namespace ui = kinetra::ui;
    const Theme calm = kinetra::ui::default_theme();
    const float tile = 30 * scale;
    const float gap = 4 * scale;
    ui::draw_frame(runtime, {corner - Vec2{gap, gap}, {width + (2 * gap), (4 * (tile + gap)) + gap}},
                   ui::panel_frame(calm), scale);
    for (std::size_t i = 0; i < labs.size(); ++i) {
        const Rect rect{{corner.x, corner.y + (static_cast<float>(i) * (tile + gap))}, {width, tile}};
        const bool lit = i == 1;
        ui::draw_frame(runtime, rect, ui::control_frame(themes[i], lit), scale);
        ui::draw_frame(runtime, {rect.corner, {3 * scale, tile}}, {.fill = themes[i].colors.accent}, scale);
        ui::draw_text(runtime, calm, ui::TextRole::heading, labs[i],
                      {rect.left() + (12 * scale), rect.top() + (tile / 2) - (4 * scale)}, scale,
                      themes[i].colors.accent);
    }
}

/// The title line of a mockup, in Calm's title style, and a note under it.
void heading(kinetra::Runtime &runtime, std::string_view title, std::string_view note) {
    namespace ui = kinetra::ui;
    const Theme calm = kinetra::ui::default_theme();
    ui::draw_text(runtime, calm, ui::TextRole::heading, title, {48, 28}, 4);
    ui::draw_text(runtime, calm, ui::TextRole::small, note, {48, 84}, 2.5f);
}

void accents(Stage &stage, const AccentSet &set) {
    auto &runtime = stage.runtime();
    std::array<Theme, 4> themes;
    for (std::size_t i = 0; i < themes.size(); ++i)
        themes[i] = with_accent(set.accents[i]);
    const auto clash = kinetra::find_clash(set.accents, 1);
    std::string note = "Calm with each lab's accent. Closest pair for any color vision: ";
    if (clash) {
        note += std::string(labs[clash->first]) + " and " + std::string(labs[clash->second]) + ", " +
                std::string(kinetra::vision_name(clash->vision)) + ", " +
                std::to_string(static_cast<int>(std::round(clash->distance * 100))) + "/100";
    }
    note += " (safe from 7/100)";
    runtime.begin(style_world);
    heading(runtime, set.name, note);
    launcher_tiles(runtime, themes, {60, 160}, 400);
    const float width = 330;
    for (std::size_t i = 0; i < labs.size(); ++i)
        lab_panel(runtime, themes[i], labs[i], {520 + (static_cast<float>(i) * (width + 20)), 150}, width);
    runtime.end();
    stage.write_frame();
}

void accents_a(Stage &stage) {
    accents(stage, sets[0]);
}
void accents_b(Stage &stage) {
    accents(stage, sets[1]);
}
void accents_c(Stage &stage) {
    accents(stage, sets[2]);
}

/// The extras beyond the accent, each beside its lab in Calm: Dotio in the pixel font, i4sim
/// with square corners and tight rows. Accents from set A.
void extras(Stage &stage) {
    auto &runtime = stage.runtime();
    const Theme dotio = with_accent(sets[0].accents[1]);
    const Theme i4sim = with_accent(sets[0].accents[2]);
    runtime.begin(style_world);
    heading(runtime, "EXTRAS BEYOND THE ACCENT",
            "Left of each pair: Calm with the accent alone. Right: with the extra.");
    const float width = 400;
    lab_panel(runtime, dotio, "DOTIO", {60, 160}, width);
    lab_panel(runtime, pixel(dotio), "DOTIO: PIXEL FONT", {60 + width + 20, 160}, width);
    lab_panel(runtime, i4sim, "I4SIM", {1000, 160}, width);
    lab_panel(runtime, tight(i4sim), "I4SIM: TIGHT", {1000 + width + 20, 160}, width);
    runtime.end();
    stage.write_frame();
}
} // namespace lab_looks
} // namespace

std::vector<Scene> style_scenes() {
    return {{"style-calm", SceneKind::screenshot, 1920, 1080, style_calm, Gallery::style},
            {"demo-explain-clip", SceneKind::clip, 960, 540, demo_explain, Gallery::style},
            {"i4sim-explain-clip", SceneKind::clip, 960, 540, i4sim_explain, Gallery::style},
            {"dotio-explain-clip", SceneKind::clip, 960, 540, dotio_explain, Gallery::style},
            {"evo-explain-brain", SceneKind::screenshot, 1280, 800, evo_explain_brain, Gallery::style},
            {"evo-explain-camp", SceneKind::screenshot, 1280, 800, evo_explain_camp, Gallery::style},
            {"dotio-enemy-states", SceneKind::screenshot, 1920, 1080, dotio_enemy_states, Gallery::style},
            {"lab-accents-a", SceneKind::screenshot, 1920, 1080, lab_looks::accents_a, Gallery::style},
            {"lab-accents-b", SceneKind::screenshot, 1920, 1080, lab_looks::accents_b, Gallery::style},
            {"lab-accents-c", SceneKind::screenshot, 1920, 1080, lab_looks::accents_c, Gallery::style},
            {"lab-extras", SceneKind::screenshot, 1920, 1080, lab_looks::extras, Gallery::style}};
}
} // namespace capture
