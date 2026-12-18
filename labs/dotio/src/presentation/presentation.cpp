#include "dotio/presentation/presentation.h"
#include "dotio/ai/wander.h"
#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/theme.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/help_view.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/inspector_view.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/camera.h>

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <string_view>

namespace dotio {
using namespace kinetra;
namespace ui = kinetra::ui;
Color wall_color(int absolute_row, int absolute_column) {
    // Echo the original row/column gradient without dark corners or hard color resets.
    return {0.32f + 0.12f * std::sin(static_cast<float>(absolute_row) * 0.055f),
            0.36f + 0.14f * std::sin(static_cast<float>(absolute_column) * 0.055f + 2.094f),
            float(0.42 + 0.15 * std::sin((double(absolute_row) + absolute_column) * 0.035 + 4.189))};
}

const Bindings<Action> &bindings() {
    static const Bindings<Action> dotio = [] {
        Bindings<Action> result;
        result.move = kinetra_lab::bindings().move;
        result[Action::fire] = {{}, {MouseButton::left}};
        result[Action::map] = {{{Key::m}}, {}};
        return result;
    }();
    return dotio;
}

ui::TouchControls<Action> touch_controls() {
    return ui::TouchControls<Action>{
        {ui::move_stick<Action>(), ui::action_stick(Action::fire, ui::TouchCorner::bottom_right, "FIRE")}};
}

Commands read_commands(const Actions &actions, const Input &input, const Camera2D &camera, Vec2 player) {
    Commands commands;
    commands.direction = actions.move;
    commands.camera_pan = commands.direction;
    const Vec2 mouse = camera.screen_to_world(input.mouse);
    const Vec2 stick = actions.stick[static_cast<std::size_t>(Action::fire)];
    // Only the direction from the player counts (Player::shoot), taken where the player stands
    // after it moved in the frame's ticks: a point far along the stick keeps that direction.
    constexpr float stick_aim_distance = 1000;
    commands.aim =
        stick.x != 0 || stick.y != 0 ? player + kinetra::normalized(stick) * stick_aim_distance : mouse;
    commands.shoot = actions[Action::fire].held || actions[Action::fire].started;

    commands.teleport = input.clicked;
    commands.teleport_target = mouse;

    commands.zoom_steps = input.wheel;

    return commands;
}

Commands read_commands(const Input &input, const Camera2D &camera) {
    return read_commands(read_actions(input, bindings()), input, camera, {});
}

namespace {
/// Draws circles and segments given in legacy pixels, culled against the view.
class RuntimeRenderer {
    /// Screen radius in pixels under which a body shows no glyph.
    static constexpr float min_glyph_radius = 6;
    Runtime &runtime_;
    Vec2 half_view_;

    // Reject whole primitive bounds before circle tessellation and vertex uploads.
    // Keep edge-crossing circles and segments even when their centers are offscreen.
    bool visible(Vec2 center, Vec2 half) const {
        const auto delta = center - runtime_.camera.position;
        return std::abs(delta.x) <= half_view_.x + half.x && std::abs(delta.y) <= half_view_.y + half.y;
    }

  public:
    explicit RuntimeRenderer(Runtime &runtime)
        : runtime_(runtime), half_view_(runtime.camera.viewport / (2 * runtime.camera.pixels_per_unit)) {}
    void draw_circle(kinetra::Vec2 center, float radius, kinetra::Color color) {
        const auto position = to_world(center);
        const float world_radius = radius / 25;
        if (visible(position, {world_radius, world_radius}))
            runtime_.renderer().circle(position, world_radius, color);
    }
    /// Draws `glyph` inside a body at `center` of `radius`, both in legacy pixels, in the floor's
    /// color: strokes a fifth of the radius wide, at least one and a half screen pixels. Left
    /// out where the body is under min_glyph_radius on screen, at Debug Mode's far zoom, where
    /// no glyph could be read.
    void draw_glyph(dotio::StateGlyph glyph, kinetra::Vec2 center, float radius) {
        const auto at = to_world(center);
        const float world_radius = radius / 25;
        if (world_radius * runtime_.camera.pixels_per_unit < min_glyph_radius ||
            !visible(at, {world_radius, world_radius}))
            return;
        // The glyph's strokes on a unit square, scaled to under half the body's radius.
        const float size = world_radius * 0.45f;
        const float width = std::max(world_radius * 0.2f, 1.5f / runtime_.camera.pixels_per_unit);
        const auto ink = dotio::state_color::floor;
        const auto stroke = [&](Vec2 from, Vec2 to) {
            runtime_.renderer().line(at + from * size, at + to * size, width, ink);
        };
        switch (glyph) {
        case dotio::StateGlyph::wave:
            stroke({-1, 0}, {-0.5f, 0.45f});
            stroke({-0.5f, 0.45f}, {0, 0});
            stroke({0, 0}, {0.5f, -0.45f});
            stroke({0.5f, -0.45f}, {1, 0});
            break;
        case dotio::StateGlyph::chevron:
            stroke({-0.5f, 0.8f}, {0.4f, 0});
            stroke({0.4f, 0}, {-0.5f, -0.8f});
            break;
        case dotio::StateGlyph::cross:
            stroke({-0.7f, -0.7f}, {0.7f, 0.7f});
            stroke({-0.7f, 0.7f}, {0.7f, -0.7f});
            break;
        case dotio::StateGlyph::plus:
            stroke({-0.85f, 0}, {0.85f, 0});
            stroke({0, -0.85f}, {0, 0.85f});
            break;
        case dotio::StateGlyph::exclamation:
            stroke({0, 0.9f}, {0, -0.2f});
            runtime_.renderer().circle(at + Vec2{0, -0.72f} * size, std::max(width * 0.75f, size * 0.16f),
                                       ink);
            break;
        }
    }
    void draw_segment(kinetra::Segment segment, kinetra::Color color) {
        const auto start = to_world(segment.start), end = to_world(segment.end);
        const Vec2 half{std::abs(end.x - start.x) / 2 + 0.03f, std::abs(end.y - start.y) / 2 + 0.03f};
        if (visible((start + end) / 2, half))
            runtime_.renderer().line(start, end, 0.06f, color);
    }
};

/// The bodies, in the order they overlap: every active enemy, each followed by `after_enemy`
/// before the next is drawn, then the arrows, the bolts and the player. In Debug Mode every
/// enemy shows its state's color and glyph, as the AI labels and the PATHS swatches show the
/// color; outside it an enemy shows ATTACK's, but a kamikaze, which shows its own.
void draw_bodies(RuntimeRenderer &renderer, dotio::Simulation &simulation, bool debug,
                 const std::function<void(dotio::Enemy &)> &after_enemy) {
    for (auto &enemy : simulation.get_enemies()) {
        if (!enemy.is_active)
            continue;
        // The glyph follows the color: the state's own where its color shows, the cross of
        // ATTACK on every other enemy.
        const bool own = debug || enemy.is<dotio::Kamikaze>();
        renderer.draw_circle(enemy.body.position, enemy.body.radius,
                             own ? enemy.state_traits().color : dotio::state_color::attack);
        renderer.draw_glyph(own ? enemy.state_traits().glyph : dotio::Attack::traits.glyph,
                            enemy.body.position, enemy.body.radius);
        after_enemy(enemy);
    }
    for (auto &arrow : simulation.get_arrows())
        if (arrow.is_active)
            renderer.draw_segment(
                {arrow.body.position, arrow.body.position - kinetra::normalized(arrow.body.velocity) * 30.0f},
                {1.0f, 0.8f, 0.8f, 1.0f});
    for (auto &bolt : simulation.get_bolts())
        if (bolt.is_active)
            renderer.draw_circle(bolt.body.position, dotio::Bolt::radius, {1.0f, 0.3f, 0.0f, 1.0f});
    const auto &player = simulation.get_player();
    renderer.draw_circle(player.body.position, player.body.radius, player_color);
}
Color color_of_state(dotio::Enemy &enemy) {
    return enemy.state_traits().color;
}
/// The arrow for `value` as its share of `limit`, both in legacy pixels per update: one
/// arrow_reference long at the limit, in world units and world axes.
Vec2 share_arrow(Vec2 value, float limit) {
    // to_world() takes legacy pixels, so the reference goes in as pixels too.
    return to_world(kinetra::arrow_vector(value, limit, from_world({arrow_reference, 0}).x));
}
/// The ring around the selected enemy that shows where an arrow at its limit ends.
constexpr Color limit_ring_color{1, 1, 1, 0.35f};
/// The velocity vectors of the crates.
constexpr Color prop_vector_color{1, 0.8f, 0.2f};
/// One arrow of FORCES: a force as its share of the enemy's steering limit, its color and
/// its style.
struct ForceArrow {
    Vec2 vector;
    Color color;
    const kinetra::ArrowStyle *style;
};
/// The parts of FORCES that are on for `enemy`, in world units. RESULT comes first and is the
/// widest, so the parts are drawn inside it and a part that decides the result alone shows in
/// its own color with a white edge.
std::vector<ForceArrow> force_arrows(dotio::Enemy &enemy, const Layers &layers) {
    std::vector<ForceArrow> arrows;
    const float limit = enemy.steering_limit();
    const auto add = [&](Vec2 force, Color color, const kinetra::ArrowStyle &style) {
        arrows.push_back({share_arrow(force, limit), color, &style});
    };
    if (layers.shows(Layer::result_force))
        add(enemy.steering() + enemy.separation(), layer_color::result_force, kinetra::result_arrow);
    // The approach to a passing target replaces the state's movement, so only one of the two
    // is ever nonzero.
    if (layers.shows(Layer::state_force) && !enemy.steered_passing())
        add(enemy.steering(), layer_color::state_force, kinetra::force_arrow);
    if (layers.shows(Layer::passing_force) && enemy.steered_passing())
        add(enemy.steering(), layer_color::passing_force, kinetra::force_arrow);
    if (layers.shows(Layer::separation_force))
        add(enemy.separation(), layer_color::separation_force, kinetra::force_arrow);
    return arrows;
}
void panel(Runtime &runtime, Vec2 center, Vec2 half, Color color) {
    runtime.renderer().box(runtime.camera.screen_to_world(center), half / runtime.camera.pixels_per_unit, 0,
                           color);
}
/// Half the size of a wall cell, in world units.
constexpr Vec2 wall_half{2, 2};
/// Calls `wall(center, row, column)` for every wall cell that `camera` may show, with its center
/// in world units and its row and column in the resident window, culled against the view.
void for_each_wall(dotio::Simulation &world, const Camera2D &camera,
                   const std::function<void(Vec2, int, int)> &wall) {
    const auto top_left = from_world(camera.screen_to_world({0, 0}));
    const auto bottom_right = from_world(camera.screen_to_world(camera.viewport));
    const int first_row = int(std::floor(top_left.y / 100)) - 1;
    const int last_row = int(std::floor(bottom_right.y / 100)) + 1;
    const int first_col = int(std::floor(top_left.x / 100)) - 1;
    const int last_col = int(std::floor(bottom_right.x / 100)) + 1;
    for (int row = first_row; row <= last_row; ++row)
        for (int column = first_col; column <= last_col; ++column)
            if (world.terrain_cell(row, column))
                wall(
                    to_world({static_cast<float>(column) * 100.f + 50, static_cast<float>(row) * 100.f + 50}),
                    row, column);
}
/// The HUD's bar labels, in the order of HudLayout::bars.
constexpr std::array<std::string_view, 3> bar_labels{"HEALTH", "MANA", "BULLET SPEED"};
constexpr std::array<std::string_view, 3> bar_cards{"dotio.hud.health", "dotio.hud.mana",
                                                    "dotio.hud.bullet_speed"};
} // namespace

PresentedPositions::PresentedPositions(Application &application) {
    const auto &before = application.before_tick();
    const auto &after = application.after_tick();
    const auto objects = application.moving_objects();
    const auto offset = application.simulation().world_offset();
    const auto blend = float(application.interpolation());
    for (std::size_t i = 0; i < objects.size() && i < before.size() && i < after.size(); ++i) {
        auto *object = objects[i];
        if (!object->is_active || !before[i] || !after[i])
            continue;
        // Anything but the last tick moved it (teleport, respawn into the slot): exact.
        const auto absolute = object->body.position + offset;
        if (absolute != *after[i])
            continue;
        simulated_.emplace_back(object, object->body.position);
        object->body.position = {before[i]->x + (after[i]->x - before[i]->x) * blend - offset.x,
                                 before[i]->y + (after[i]->y - before[i]->y) * blend - offset.y};
    }
}
PresentedPositions::~PresentedPositions() {
    for (auto &[object, position] : simulated_)
        object->body.position = position;
}

Vec2 drawn_camera_shift(Application &application) {
    if (application.ghost)
        return {};
    const auto *locked = application.camera_target();
    const dotio::StaticObject &followed =
        locked ? static_cast<const dotio::StaticObject &>(*locked) : application.simulation().get_player();
    const auto simulated = followed.body.position;
    const PresentedPositions presented(application);
    return to_world(followed.body.position) - to_world(simulated);
}

void render(Runtime &runtime, Application &application, const SettingsOverlay &settings,
            const DebugMenu &menu, const InspectorView *inspector,
            const std::function<void(const Camera2D &)> &on_top, const ui::TouchControls<Action> *controls,
            const HudPlaces &places) {
    auto &world = application.simulation();
    // The camera follows the drawn player, or the drawn enemy it is locked on, not the
    // simulated one; Ghost moves per frame and needs no correction. Restored after the frame.
    const auto shift = drawn_camera_shift(application);
    const auto snapshot = inspector && !settings.visible() ? application.inspect_enemy() : std::nullopt;
    const PresentedPositions presented(application);
    const kinetra::ScopedCameraShift follow_drawn_body(runtime.camera, shift);
    runtime.begin(dotio::state_color::floor);
    RuntimeRenderer renderer(runtime);
    const auto offset = world.world_offset();
    const int row_offset = int(std::lround(offset.y / dotio::Grid::cell_size));
    const int column_offset = int(std::lround(offset.x / dotio::Grid::cell_size));
    for_each_wall(world, runtime.camera, [&](Vec2 center, int row, int column) {
        runtime.renderer().box(center, wall_half, 0, wall_color(row + row_offset, column + column_offset));
        if (application.debug && application.layers.selected(Layer::collision_shapes))
            draw_debug_box(runtime, center, wall_half, 0, {0.6f, 0.8f, 1});
    });
    // The velocity vectors and the steering forces go over the bodies, after them: they are
    // short, and one that ends under a neighbor would not say how it ends. Routes go under.
    // Every velocity is drawn as its share of the body's top speed: for an enemy the speed
    // its state's force settles at, for the player that of its own gain per update, and for a
    // crate, which has no limit of its own, the player's, who pushes it.
    const bool vectors = application.debug && application.layers.selected(Layer::velocity);
    const auto enemy_vector = [&](dotio::Enemy &enemy) {
        return share_arrow(enemy.body.velocity, enemy.settling_speed(enemy.steering_limit()));
    };
    const auto &player = world.get_player();
    const float player_top_speed = player.settling_speed(player.speed);
    const auto player_vector = share_arrow(player.body.velocity, player_top_speed);
    const auto prop_vector = [&](const auto &prop) {
        return share_arrow(prop.body.velocity, player_top_speed);
    };
    const auto draw_velocity = [&](Vec2 position, Vec2 vector, Color color) {
        kinetra::draw_debug_arrow(runtime, to_world(position), vector, arrow_reference, color,
                                  kinetra::velocity_arrow);
    };
    const bool forces = application.debug && application.layers.selected(Layer::forces);
    // Every enemy's route goes under the bodies, so it never hides the player, a crate or
    // another enemy; the start of an enemy's own route is drawn over that enemy alone, right
    // after it, so the enemies drawn later cover it again where they overlap.
    const auto shows_path = [&](dotio::Enemy &enemy) {
        const auto &layers = application.layers;
        return application.debug && enemy.is_active && !enemy.frozen &&
               ((layers.shows(Layer::wander_paths) && enemy.is<Wander>()) ||
                (layers.shows(Layer::pursue_paths) && enemy.is<Pursue>()) ||
                (layers.shows(Layer::kamikaze_paths) && enemy.is<Kamikaze>()) ||
                (layers.shows(Layer::recover_paths) && enemy.is<Recover>()));
    };
    const float path_width = runtime.camera.world_length(kinetra_lab::route_line_pixels);
    // Lines from `start` through `route`, in legacy pixels.
    const auto draw_path = [&](Vec2 start, std::span<const Vec2> route, Color color) {
        kinetra_lab::draw_route(runtime, start, route, color, [](Vec2 point) { return to_world(point); });
    };
    for (auto &enemy : world.get_enemies())
        if (shows_path(enemy))
            draw_path(enemy.body.position, enemy.route.route(), color_of_state(enemy));
    // The aids under the bodies: the trail, the cells searched and the neighbors touched, the
    // line to the partner of a planned pass and the velocity wanted. Only the enemies whose
    // updates recorded them (Enemy::aided) have any.
    const bool aids = application.debug && application.layers.selected(Layer::aids);
    // The parts of AIDS that are selected; each is drawn only while AIDS itself is on.
    const struct {
        bool encounter, wanted, trail, sensing;
    } parts{application.layers.selected(Layer::encounter), application.layers.selected(Layer::wanted),
            application.layers.selected(Layer::trail), application.layers.selected(Layer::sensing)};
    auto &enemies = world.get_enemies();
    const auto plans =
        aids && parts.encounter ? world.passing_plans() : std::vector<kinetra::PassingPlanState>{};
    // The enemy or the player that shares a planned pass with the enemy in `slot`, if any.
    const auto partner_of = [&](std::size_t slot) -> const dotio::PhysicsObject * {
        for (const auto &plan : plans)
            for (std::size_t side = 0; side < 2; ++side)
                if (plan.movers[side] == slot) {
                    const auto other = plan.movers[1 - side];
                    if (other < enemies.get_size())
                        return &enemies[other];
                    return &world.get_player();
                }
        return nullptr;
    };
    const auto wanted_arrow = [&](dotio::Enemy &enemy) {
        return share_arrow(enemy.wanted(), enemy.settling_speed(enemy.steering_limit()));
    };
    const float aid_width = runtime.camera.world_length(2);
    for (std::size_t slot = 0; aids && slot < enemies.get_size(); ++slot) {
        auto &enemy = enemies[slot];
        if (parts.trail)
            if (const auto *trail = application.trail(slot))
                kinetra::draw_debug_trail(runtime, *trail, layer_color::trail, 2,
                                          [&](Vec2 point) { return to_world(point - offset); });
        if (!enemy.is_active || !enemy.aided)
            continue;
        if (parts.sensing) {
            const float cell = dotio::Grid::cell_size;
            for (const auto &entry : enemy.sensed_cells())
                draw_debug_box(runtime,
                               to_world(dotio::Grid::origin +
                                        Vec2{float(entry.column) + 0.5f, float(entry.row) + 0.5f} * cell),
                               Vec2{cell, cell} / 50, 0, layer_color::sensing);
            for (const auto &contact : enemy.contacts())
                draw_debug_circle(runtime, to_world(contact.position), contact.radius / 25,
                                  layer_color::sensing);
        }
        if (const auto *partner = parts.encounter ? partner_of(slot) : nullptr)
            runtime.renderer().line(to_world(enemy.body.position), to_world(partner->body.position),
                                    aid_width, layer_color::encounter);
    }
    for (const auto &prop : world.get_objects()) {
        const auto center = to_world(prop.body.position);
        renderer.draw_circle(prop.body.position, prop.body.radius, {0.65f, 0.45f, 0.2f, 1});
        if (application.debug && application.layers.selected(Layer::collision_shapes))
            draw_debug_circle(runtime, center, prop.body.radius / 25, {1, 0.8f, 0.2f});
    }
    draw_bodies(renderer, world, application.debug, [&](dotio::Enemy &enemy) {
        if (shows_path(enemy)) {
            // Less half the line's width, in legacy pixels, so the line's edge stays on the enemy.
            const auto start =
                kinetra::polyline_within(enemy.body.position, enemy.route.route(),
                                         enemy.body.radius - from_world({path_width / 2, 0}).x);
            draw_path(start.front(), std::span(start).subspan(1), color_of_state(enemy));
        }
    });
    // draw_bodies() draws the player last; the arrows follow, over every body. What changed each
    // active enemy's velocity in the last update, which kinetra::steer() has no part in: its
    // state or the approach to a passing target, the push out of its neighbors, and their sum.
    if (vectors) {
        for (const auto &prop : world.get_objects())
            draw_velocity(prop.body.position, prop_vector(prop), prop_vector_color);
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active)
                draw_velocity(enemy.body.position, enemy_vector(enemy), layer_color::vectors);
        draw_velocity(player.body.position, player_vector, layer_color::vectors);
    }
    for (auto &enemy : world.get_enemies()) {
        if (!enemy.is_active)
            continue;
        if (forces)
            for (const auto &force : force_arrows(enemy, application.layers))
                kinetra::draw_debug_arrow(runtime, to_world(enemy.body.position), force.vector,
                                          arrow_reference, force.color, *force.style);
        if (aids && parts.wanted && enemy.aided)
            kinetra::draw_debug_arrow(runtime, to_world(enemy.body.position), wanted_arrow(enemy),
                                      arrow_reference, layer_color::wanted, kinetra::velocity_arrow);
    }
    // Over the bodies: the partner of each aided enemy's planned pass.
    for (std::size_t slot = 0; aids && parts.encounter && slot < enemies.get_size(); ++slot)
        if (enemies[slot].is_active && enemies[slot].aided)
            if (const auto *partner = partner_of(slot))
                draw_debug_circle(runtime, to_world(partner->body.position), partner->body.radius / 25 + 0.1f,
                                  layer_color::encounter);
    if (const auto *enemy = application.selected_enemy()) {
        draw_debug_circle(runtime, to_world(enemy->body.position), enemy->body.radius / 25 + 0.1f, {1, 1, 0});
        // Where an arrow of the selected enemy ends at its limit, while one shows.
        if (vectors || forces || (aids && parts.wanted))
            draw_debug_circle(runtime, to_world(enemy->body.position), arrow_reference, limit_ring_color);
    }
    if (application.debug) {
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active)
                continue;
            const auto position = to_world(enemy.body.position);
            if (application.layers.selected(Layer::active_agents) && !enemy.frozen)
                runtime.renderer().circle(position, 0.18f, {1, 1, 0});
            if (application.layers.selected(Layer::collision_shapes))
                draw_debug_circle(runtime, position, enemy.body.radius / 25, layer_color::collisions);
            if (application.layers.selected(Layer::ai_states)) {
                const std::string_view label = enemy.state_traits().label;
                const auto screen = runtime.camera.world_to_screen(position);
                if (screen.x >= 0 && screen.y >= 0 && screen.x < runtime.camera.viewport.x &&
                    screen.y < runtime.camera.viewport.y) {
                    // Match the projected body size while keeping text and clearance in screen pixels.
                    const float radius = enemy.body.radius / 25 * runtime.camera.pixels_per_unit;
                    const auto &look = runtime.theme();
                    const float width = ui::drawn_text_width(runtime, look, ui::TextRole::body, label);
                    const Vec2 origin = screen + Vec2{-width / 2, -radius - 6 - 7};
                    ui::draw_text(runtime, look, ui::TextRole::body, label, origin, 1, color_of_state(enemy));
                }
            }
        }
    }
    if (application.debug && application.layers.selected(Layer::collision_shapes)) {
        draw_debug_circle(runtime, to_world(world.get_player().body.position),
                          world.get_player().body.radius / 25, layer_color::collisions);
        for (const auto &bolt : world.get_bolts())
            if (bolt.is_active)
                draw_debug_circle(runtime, to_world(bolt.body.position), dotio::Bolt::radius / 25, {1, 1, 0});
    }
    if (application.debug)
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active)
                continue;
            if (application.layers.selected(Layer::hiding_hits) && enemy.is<Recover>()) {
                kinetra::Vec2 hit{};
                if (application.simulation().grid().is_intersecting_any_cell(
                        {enemy.body.position, enemy.target}, hit)) {
                    runtime.renderer().line(to_world(enemy.body.position), to_world(enemy.target), 0.04f,
                                            layer_color::hiding_hits);
                    runtime.renderer().circle(to_world(hit), 0.2f, {1, 1, 0});
                }
            }
        }
    const auto hud = hud_layout(
        application, runtime.camera.viewport,
        [&runtime](std::string_view text) {
            return ui::drawn_text_width(runtime, runtime.theme(), ui::TextRole::body, text);
        },
        controls, places);
    const std::array values{player.health / player.max_health, player.mana / player.max_mana,
                            static_cast<float>(player.kills - 1) / player.max_bullet_kills};
    {
        // The bars fade as one, their panels and labels by the same amount.
        const kinetra::ScopedOpacity faded(runtime.renderer(), places.bars.opacity);
        for (std::size_t i = 0; i < values.size(); ++i) {
            const auto &bar = hud.bars[i];
            panel(runtime, bar.center(), bar.size / 2, runtime.theme().colors.surface);
            const float width = bar.size.x * std::clamp(values[i], 0.f, 1.f);
            if (width > 0)
                panel(runtime, {bar.corner.x + width / 2, bar.center().y}, {width / 2, bar.size.y / 2},
                      hud_bar_colors[i]);
            ui::draw_text(runtime, runtime.theme(), ui::TextRole::body, bar_labels[i],
                          bar.corner + Vec2{4, 4} * hud.scale, hud.scale, runtime.theme().colors.bright);
        }
    }
    if (!hud.population.empty())
        ui::draw_text(runtime, runtime.theme(), ui::TextRole::body, hud.population, hud.population_origin,
                      hud.statistics_scale, hud::statistics_color);
    if (!hud.rates.empty())
        ui::draw_text(runtime, runtime.theme(), ui::TextRole::body, hud.rates, hud.rates_origin,
                      hud.statistics_scale, hud::statistics_color);
    if (controls)
        controls->draw(runtime, runtime.theme());
    // Over the touch controls: the world runs on under the large map, and any press closes it.
    draw_map(runtime, application, snapshot.has_value(), places);
    // The grips over the HUD, at full opacity; behind the settings panel the world takes no press.
    if (!settings.visible())
        draw_hud_grips(runtime, application, snapshot.has_value(), controls, places);
    if (menu.visible)
        menu.draw(runtime, application.debug_entries());
    kinetra::draw_inspector(runtime, menu, inspector, snapshot ? &*snapshot : nullptr,
                            application.frame_times ? &runtime.pacer().frame_times() : nullptr,
                            kinetra_lab::statistics_space);
    settings.draw(runtime);
    if (on_top)
        on_top(runtime.camera);
    runtime.end();
}

float hud_text_width(std::string_view text) {
    return ui::text_width(dotio::theme(), ui::TextRole::body, text);
}

float hud_grip_size(Vec2 viewport) {
    return dotio::theme().metrics.row_height * DebugMenu::scale(viewport);
}

ui::Rect hud_area(Vec2 viewport) {
    return {{0, 0}, viewport};
}

ui::Rect hud_bounds(Vec2 viewport) {
    const float top = std::min(viewport.y, SettingsOverlay::toolbar_height);
    return {{0, top}, {viewport.x, viewport.y - top}};
}

HudLayout hud_layout(Application &application, Vec2 viewport,
                     const std::function<float(std::string_view)> &width,
                     const ui::TouchControls<Action> *controls, const HudPlaces &places) {
    HudLayout hud;
    const float window_scale = std::min({2.f, viewport.x / 270, viewport.y / 240});
    hud.scale = window_scale;
    // Beside the touch controls, the bars go between the sticks: from the inner edge of the
    // left corner's controls to that of the right corner's.
    const bool touch = controls && controls->shown();
    float left = 0, right = viewport.x, controls_top = viewport.y;
    if (touch) {
        for (const auto &state : controls->states()) {
            if (state.center.x < viewport.x / 2)
                left = std::max(left, state.center.x + state.radius);
            else
                right = std::min(right, state.center.x - state.radius);
            controls_top = std::min(controls_top, state.center.y - state.radius);
        }
        hud.scale = std::min(hud.scale, std::max(0.f, right - left) / 200);
    }
    // The bars' grip (hud_grips.h) stands left of them, so it covers no label: bottom left the
    // bars start one grip further right; between the sticks the grip and the bars are centered
    // together where the room allows, else the bars alone, with the grip just inside them.
    const float grip = hud_grip_size(viewport);
    const float grip_shift = touch ? (right - left >= 184 * hud.scale + grip ? grip / 2 : 0) : grip;
    for (std::size_t i = 0; i < hud.bars.size(); ++i) {
        const float y = viewport.y - (62.f - static_cast<float>(i) * 18) * hud.scale;
        const float x = (touch ? (left + right) / 2 - 92 * hud.scale : 8 * hud.scale) + grip_shift;
        hud.bars[i] = {{x, y - 7 * hud.scale}, Vec2{184, 14} * hud.scale};
    }
    hud.bars_group = {hud.bars[0].corner, Vec2{184, 50} * hud.scale};
    if (places.bars.placement) {
        const auto moved = ui::placed(*places.bars.placement, hud.bars_group.size, hud_area(viewport),
                                      DebugMenu::scale(viewport), hud_bounds(viewport));
        for (auto &bar : hud.bars)
            bar.corner += moved.corner - hud.bars_group.corner;
        hud.bars_group = moved;
    }
    if (!application.statistics)
        return hud;
    hud.rates = "FPS " + std::to_string(int(application.frame_rate.rate())) + " UPS " +
                std::to_string(int(application.update_rate.rate())) + " TPS " +
                std::to_string(int(application.decision_rate.rate()));
    // Slow motion lowers the UPS shown; the line says why.
    if (application.time().speed() != 1)
        hud.rates += " SLOW " + std::string(application.time().speed_label());
    if (application.debug) {
        const auto counts = application.agent_counts();
        hud.population =
            "AGENTS " + std::to_string(counts.loaded) + " ACTIVE " + std::to_string(counts.active);
    }
    const float widest = std::max(width(hud.rates), width(hud.population));
    // The window's scale: the bars' may have shrunk to fit between the touch sticks.
    hud.statistics_scale = std::min(window_scale, viewport.x / (widest + 17));
    // On narrow windows, place the block above the health/mana HUD instead of over its bars;
    // beside the touch controls, above the FIRE stick.
    const bool overlaps_hud = viewport.x - (widest + 9) * hud.statistics_scale < 200 * hud.scale;
    const float baseline = touch ? controls_top - 11 * hud.statistics_scale
                                 : viewport.y - (overlaps_hud ? 80 : 18) * hud.statistics_scale;
    const auto row = [&](const std::string &text, float y, Vec2 &origin, ui::Rect &rect) {
        const float scale = hud.statistics_scale;
        origin = {viewport.x - (width(text) + 9) * scale, y};
        rect = {origin - Vec2{2, 2} * scale, Vec2{width(text) + 4, 11} * scale};
    };
    if (!hud.population.empty())
        row(hud.population, baseline - 12 * hud.statistics_scale, hud.population_origin, hud.population_rect);
    row(hud.rates, baseline, hud.rates_origin, hud.rates_rect);
    return hud;
}

std::string_view state_card(const Enemy &enemy) {
    if (enemy.is<Wander>())
        return "dotio.state.wander";
    if (enemy.is<Attack>())
        return "dotio.state.attack";
    if (enemy.is<Pursue>())
        return "dotio.state.pursue";
    if (enemy.is<Recover>())
        return "dotio.state.recover";
    return "dotio.state.kamikaze";
}

void explain_screen(ui::Frame &frame, Application &application, const SettingsOverlay &settings,
                    const DebugMenu &menu, const InspectorView *inspector, const Camera2D &camera,
                    const ui::TouchControls<Action> *controls, const HudPlaces &places) {
    auto &world = application.simulation();
    const auto circle = [&frame](Vec2 center, float radius, std::string_view card) {
        const std::array core{to_world(center)};
        frame.explain_world(core, radius / 25, card);
    };
    {
        // As render() draws them: the walls, the crates, the enemies, the arrows, the bolts and
        // the player last, each where it is drawn between its last two ticks.
        const PresentedPositions presented(application);
        for_each_wall(world, camera, [&frame](Vec2 center, int, int) {
            const std::array core{center + Vec2{-wall_half.x, -wall_half.y},
                                  center + Vec2{wall_half.x, -wall_half.y}, center + wall_half,
                                  center + Vec2{-wall_half.x, wall_half.y}};
            frame.explain_world(core, 0, "dotio.object.wall");
        });
        for (const auto &prop : world.get_objects())
            circle(prop.body.position, prop.body.radius, "dotio.object.crate");
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active)
                circle(enemy.body.position, enemy.body.radius, state_card(enemy));
        for (auto &arrow : world.get_arrows())
            if (arrow.is_active) {
                const std::array core{
                    to_world(arrow.body.position),
                    to_world(arrow.body.position - kinetra::normalized(arrow.body.velocity) * 30.0f)};
                frame.explain_world(core, 0.1f, "dotio.object.arrow");
            }
        for (auto &bolt : world.get_bolts())
            if (bolt.is_active)
                circle(bolt.body.position, dotio::Bolt::radius, "dotio.object.bolt");
        const auto &player = world.get_player();
        circle(player.body.position, player.body.radius, "dotio.object.player");
    }
    const auto viewport = camera.viewport;
    const auto hud = hud_layout(
        application, viewport, [](std::string_view text) { return hud_text_width(text); }, controls, places);
    for (std::size_t i = 0; i < hud.bars.size(); ++i)
        frame.explain(hud.bars[i], bar_cards[i]);
    if (!hud.population.empty())
        frame.explain(hud.population_rect, "dotio.hud.population");
    if (!hud.rates.empty())
        frame.explain(hud.rates_rect, "dotio.hud.rates");
    // The touch controls, over the HUD and under the menu, as render() draws them: the move
    // stick, then the FIRE stick (touch_controls()).
    if (controls && controls->shown()) {
        constexpr std::array control_cards{"dotio.hud.move_stick", "dotio.hud.fire_stick"};
        const auto states = controls->states();
        for (std::size_t i = 0; i < states.size() && i < control_cards.size(); ++i)
            frame.explain({states[i].center - Vec2{states[i].radius, states[i].radius},
                           Vec2{2 * states[i].radius, 2 * states[i].radius}},
                          control_cards[i]);
    }
    // The minimap, over the touch controls, as render() draws it.
    const bool inspecting = inspector && !settings.visible() && application.inspect_enemy();
    const auto map = map_layout(application, frame.theme(), viewport, inspecting, places);
    if (map.corner) {
        frame.explain(*map.corner, "dotio.hud.map");
        frame.explain(map.opacity, "dotio.hud.map_opacity");
        frame.explain(map.minimize, "dotio.hud.map_minimize");
    }
    if (map.large)
        frame.explain(*map.large, "dotio.hud.large_map");
    if (!settings.visible())
        explain_hud_grips(frame, application, viewport, inspecting, controls, places);
    if (menu.visible)
        menu.explain(frame, viewport, application.debug_entries(), "dotio.menu.panel");
    // Where draw_inspector() puts the inspector and the frame-time graph.
    const float scale = kinetra::inspector_graph_scale(menu, viewport);
    auto graph = kinetra::FrameTimeGraph::origin(viewport);
    graph.x += kinetra::FrameTimeGraph::width * (1 - scale);
    const auto snapshot = inspector && !settings.visible() ? application.inspect_enemy() : std::nullopt;
    if (snapshot) {
        const auto area =
            kinetra::inspector_area(menu, viewport, application.frame_times, kinetra_lab::statistics_space);
        const auto box = inspector->bounds(*snapshot, area);
        if (box.min.x < box.max.x) {
            inspector->explain(frame, *snapshot, area,
                               {.panel = "dotio.inspector.panel",
                                .close = "dotio.inspector.close",
                                .lock = "dotio.inspector.lock"});
            graph.y = box.max.y + 12;
        }
    }
    if (application.frame_times && scale > 0)
        frame.explain(
            {graph - Vec2{4, 4} * scale,
             Vec2{kinetra::FrameTimeGraph::width + 8, kinetra::FrameTimeGraph::total_height} * scale},
            "dotio.hud.frame_times");
    settings.explain(frame, viewport,
                     kinetra::SettingsCards{.panel = "dotio.settings.panel",
                                            .settings_button = "dotio.settings.settings_button",
                                            .debug_button = "dotio.settings.debug_button",
                                            .leave = "dotio.settings.difficulty",
                                            .resume = "dotio.settings.resume",
                                            .exit = "dotio.settings.exit"});
}

namespace {
/// The `systems off` part of the summary, with its separator; empty while every system runs.
std::string systems_off_text(const Application &application) {
    const auto off = application.systems_off();
    return off.empty() ? std::string() : " | " + kinetra_lab::systems_off_line(off);
}

/// The speed part of the status, with its separator: empty at the base rate, else the factor,
/// such as ` 1/4x`.
std::string speed_text(const Application &application) {
    const auto &time = application.time();
    return time.speed() == 1 ? std::string() : " " + std::string(time.speed_label());
}
} // namespace

std::string status_text(Application &application) {
    auto &player = application.simulation().get_player();
    return std::string(application.simulation().difficulty_settings().name) + " | " +
           std::string(application.paused() ? "PAUSED" : "playing") + speed_text(application) + " | health " +
           std::to_string(int(player.health)) + " | mana " + std::to_string(int(player.mana)) + " | kills " +
           std::to_string(player.kills - 1) + (application.debug ? " | DEBUG" : "") +
           (application.ghost ? " | GHOST" : "") + systems_off_text(application);
}
} // namespace dotio
