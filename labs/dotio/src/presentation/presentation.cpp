#include "dotio/presentation/presentation.h"
#include "dotio/ai/wander.h"
#include "dotio/picking.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/ghost_view.h"
#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/hunter_view.h"
#include "dotio/presentation/plan_layer.h"
#include "dotio/presentation/theme.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/status.h"
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/effects.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/inspector_view.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/solids.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/mesh.h>
#include <kinetra/view/motion.h>
#include <kinetra/view/scene_camera.h>

#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <string_view>

namespace dotio {
using namespace kinetra;
namespace ui = kinetra::ui;
Color wall_color(int absolute_row, int absolute_column) {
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
        {ui::floating(ui::move_stick<Action>()),
         ui::floating(ui::action_stick(Action::fire, ui::TouchCorner::bottom_right, "FIRE"))}};
}

Commands read_commands(const Actions &actions, const Input &input, const Pointed &pointed, Vec2 player) {
    Commands commands;
    commands.direction = actions.move;
    commands.camera_pan = commands.direction;
    const Vec2 stick = actions.stick[static_cast<std::size_t>(Action::fire)];
    constexpr float stick_aim_distance = 1000;
    commands.aim =
        stick.x != 0 || stick.y != 0 ? player + kinetra::normalized(stick) * stick_aim_distance : pointed.aim;
    commands.shoot = actions[Action::fire].held || actions[Action::fire].started;

    commands.teleport = input.clicked;
    commands.teleport_target = pointed.at;

    commands.zoom_steps = input.wheel;

    return commands;
}

Commands read_commands(const Input &input, const Camera2D &camera) {
    const Vec2 floor = camera.screen_to_world(input.mouse);
    return read_commands(read_actions(input, bindings()), input, {std::nullopt, floor, floor}, {});
}

namespace {
struct Run {
    bool floor, solids, over;
};

std::span<const Run> drawing_runs(SceneView view) {
    static constexpr std::array in_order{Run{true, true, true}};
    static constexpr std::array by_height{Run{true, false, false}, Run{false, true, false},
                                          Run{false, false, true}};
    if (view.mode == ViewMode::flat)
        return in_order;
    return by_height;
}

constexpr SolidHeight bolt_rise{solid_height::player / 2 - world_length(Bolt::radius),
                                2 * world_length(Bolt::radius)};
constexpr double arrival_seconds = 0.4;
constexpr float gift_ring_width = 0.12f, gift_disc_radius = 0.68f, gift_disc_opacity = 0.3f;
constexpr float gift_mark_reach = 0.48f, crate_mark_reach = 0.28f;
constexpr float crack_width = 0.12f;
constexpr float gift_line_heights = 2;
constexpr float elite_ring_width = 0.16f, elite_ring_gap = 0.08f;
constexpr float elite_dot_radius = 0.22f, spent_dot_radius = 0.12f, elite_dot_gap = 0.18f;
constexpr float elite_mark_height = 0.2f;
constexpr float elite_ring_reach = elite_ring_gap + elite_ring_width / 2;
constexpr float elite_dot_reach = elite_ring_gap + elite_ring_width + elite_dot_gap + elite_dot_radius;
constexpr float cage_ring_width = 0.16f, cage_bar_width = 0.12f, cage_rim_height = 0.1f;
constexpr float held_radius = 16, held_height = 0.6f;
constexpr std::array<Vec2, 5> cage_bars{Vec2{-28, 25.7f}, Vec2{-14, 35.3f}, Vec2{0, 38}, Vec2{14, 35.3f},
                                        Vec2{28, 25.7f}};
constexpr SolidHeight cage_rise{0, solid_height::cage};
constexpr float ally_ring_radius = 24, ally_ring_width = 0.12f, ally_ring_height = 0.2f, ally_mark_reach = 9;
constexpr float pointer_turn = 2.26f;
constexpr float hunter_ring_radius = 33, hunter_ring_width = 0.12f, hunter_ring_height = 0.2f;
constexpr float hunter_mark_reach = 15, hunter_glow_radius = 60, hunter_glow_opacity = 0.07f;
constexpr int hunter_glow_discs = 6;
constexpr kinetra::Color crate_color{0.65f, 0.45f, 0.2f, 1};
constexpr float arrow_width = 0.06f, arrow_length = 30, arrow_height = 0.1f;
constexpr SolidHeight gift_rise{0, 0.2f};
constexpr SolidHeight arrow_rise{(solid_height::enemy - arrow_height) / 2, arrow_height};

class RuntimeRenderer {
    static constexpr float min_glyph_radius = 6;
    Runtime &runtime_;
    const SceneCamera &eye_;
    Vec2 half_view_;
    std::optional<Aabb> floor_;

    bool visible(Vec2 center, Vec2 half) const {
        if (floor_)
            return floor_->overlaps({center - half, center + half});
        const auto delta = center - runtime_.camera.position;
        return std::abs(delta.x) <= half_view_.x + half.x && std::abs(delta.y) <= half_view_.y + half.y;
    }

  public:
    RuntimeRenderer(Runtime &runtime, const SceneCamera &eye)
        : runtime_(runtime), eye_(eye),
          half_view_(runtime.camera.viewport / (2 * runtime.camera.pixels_per_unit)) {
        if (!flat())
            floor_ = visible_floor(eye, solid_height::tallest);
    }
    bool flat() const { return eye_.view().mode == ViewMode::flat; }
    void draw_circle(kinetra::Vec2 center, float radius, SolidHeight rise, kinetra::Color color) const {
        const auto position = to_world(center);
        const float world_radius = world_length(radius);
        if (visible(position, {world_radius, world_radius}))
            runtime_.solids().circle(position, world_radius, rise, color);
    }
    void draw_glyph(dotio::StateGlyph glyph, kinetra::Vec2 center, float radius, float top) const {
        const auto at = to_world(center);
        const float world_radius = world_length(radius);
        if (!visible(at, {world_radius, world_radius}))
            return;
        const float pixels_per_unit =
            flat() ? runtime_.camera.pixels_per_unit : eye_.pixels_per_unit(kinetra::at_height(at, top));
        if (world_radius * pixels_per_unit < min_glyph_radius)
            return;
        const float size = world_radius * 0.45f;
        const float width = std::max(world_radius * 0.2f, 1.5f / pixels_per_unit);
        const auto ink = dotio::state_color::floor;
        const SolidHeight rise{top, kinetra::distinct_height_in_view_heights *
                                        runtime_.camera.world_length(runtime_.camera.viewport.y)};
        const auto stroke = [&](Vec2 from, Vec2 to) {
            runtime_.solids().line(at + from * size, at + to * size, width, rise, ink);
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
        case dotio::StateGlyph::triangle:
            break;
        case dotio::StateGlyph::exclamation:
            stroke({0, 0.9f}, {0, -0.2f});
            runtime_.solids().circle(at + Vec2{0, -0.72f} * size, std::max(width * 0.75f, size * 0.16f), rise,
                                     ink);
            break;
        }
    }
    void draw_elite_marks(const dotio::Enemy &enemy, float radius, float top) const {
        const auto at = to_world(enemy.body.position);
        const float body = world_length(radius), dots = body + elite_dot_reach;
        if (!visible(at, {dots + elite_dot_radius, dots + elite_dot_radius}))
            return;
        const auto solids = runtime_.solids();
        const SolidHeight rise{std::max(top - elite_mark_height, 0.f), elite_mark_height};
        solids.ring(at, body + elite_ring_reach, elite_ring_width, {}, rise, elite_color::left);
        const int hits = enemy.full_hits();
        for (int hit = 0; hit < hits; ++hit) {
            const bool left = hit < enemy.hits_remaining;
            solids.circle(at + kinetra::unit_vector(kinetra::quarter_turn -
                                                    2 * kinetra::half_turn * float(hit) / float(hits)) *
                                   dots,
                          left ? elite_dot_radius : spent_dot_radius, rise,
                          left ? elite_color::left : elite_color::spent);
        }
    }
    void draw_hunter(const dotio::Enemy &hunter, float grown, float top) const {
        const auto at = to_world(hunter.body.position);
        const float glow = world_length(hunter_glow_radius) * grown;
        if (!visible(at, {glow, glow}))
            return;
        const auto solids = runtime_.solids();
        auto halo = state_color::hunt;
        halo.a = hunter_glow_opacity;
        for (int disc = hunter_glow_discs; disc > 0; --disc)
            solids.circle(at, glow * float(disc) / float(hunter_glow_discs),
                          {0, distinct_step() * float(hunter_glow_discs + 1 - disc)}, halo);
        draw_circle(hunter.body.position, hunter.body.radius * grown, {0, top}, state_color::hunt);
        const float share = float(hunter.hits_remaining) / float(hunter.full_hits());
        solids.ring(at, world_length(hunter_ring_radius) * grown, hunter_ring_width,
                    {kinetra::quarter_turn, -share},
                    {std::max(top - hunter_ring_height, 0.f), hunter_ring_height}, hunter_mark_color);
        solids.polygon(pointer(at, to_world(hunter.heading()) * hunter_mark_reach * grown),
                       {top, distinct_step()}, hunter_mark_color);
    }
    static std::array<Vec2, 3> pointer(Vec2 at, Vec2 tip) {
        return {at + tip, at + kinetra::rotated(tip, pointer_turn),
                at + kinetra::rotated(tip, -pointer_turn)};
    }
    void draw_gift(const dotio::Gift &gift) const {
        const auto at = to_world(gift.position);
        const float size = gift.radius() / Pickups::radius;
        const float outer = world_length(gift.radius()) + gift_ring_width * size / 2;
        if (!visible(at, {outer, outer}))
            return;
        const auto color = traits_of(gift.kind).color;
        auto dim = color;
        dim.a = gift_disc_opacity;
        const auto solids = runtime_.solids();
        solids.ring(at, world_length(gift.radius()), gift_ring_width * size,
                    {kinetra::quarter_turn, -gift.share_left()}, gift_rise, color);
        solids.circle(at, gift_disc_radius * size, gift_rise, dim);
        draw_gift_mark(gift.kind, at, gift_mark_reach * size,
                       {gift_rise.base, gift_rise.height + distinct_step()});
    }
    void draw_cage(const dotio::Cage &cage) const {
        const auto at = to_world(cage.position);
        const float radius = world_length(dotio::Cages::radius), outer = radius + cage_ring_width / 2;
        if (!visible(at, {outer, outer}))
            return;
        const auto solids = runtime_.solids();
        const SolidHeight base{0, cage_rim_height}, rim{cage_rise.top() - cage_rim_height, cage_rim_height};
        solids.ring(at, radius, cage_ring_width, {}, base, ally_color::cage);
        if (cage.opened)
            return;
        solids.circle(at, world_length(held_radius), {0, held_height}, ally_color::held);
        solids.ring(at, radius, cage_ring_width, {}, rim, ally_color::cage);
        for (const Vec2 bar : cage_bars)
            solids.line(at + Vec2{bar.x, -bar.y} / world_units, at + bar / world_units, cage_bar_width, rim,
                        ally_color::cage);
    }
    void draw_ally(const dotio::Ally &ally) const {
        const auto *fall = ally.states().get_if<dotio::Fall>();
        const float standing = fall ? float(fall->ticks_left) / float(dotio::Fall::ticks) : 1;
        const float top = solid_height::ally * standing;
        draw_circle(ally.body.position, ally.body.radius * standing, {0, top}, ally_color::ally);
        const auto at = to_world(ally.body.position);
        const float outer = world_length(ally_ring_radius) + ally_ring_width / 2;
        if (fall || !visible(at, {outer, outer}))
            return;
        const auto solids = runtime_.solids();
        solids.ring(at, world_length(ally_ring_radius), ally_ring_width,
                    {kinetra::quarter_turn, -ally.health()}, {top - ally_ring_height, ally_ring_height},
                    ally_color::ally);
        solids.polygon(pointer(at, to_world(ally.facing()) * ally_mark_reach), {top, distinct_step()},
                       dotio::state_color::floor);
    }
    void draw_cracks(const Crates::Crate &crate) const {
        const auto at = to_world(crate.body.position);
        const float radius = world_length(crate.body.radius);
        if (!crate.gift || !visible(at, {radius, radius}))
            return;
        const float step = distinct_step();
        const SolidHeight rise{solid_height::crate, step};
        const Vec2 middle{0.12f, -0.08f};
        for (const Vec2 end : {Vec2{-0.56f, 0.48f}, Vec2{-0.16f, -0.56f}, Vec2{0.64f, 0.2f}})
            runtime_.solids().line(at + middle, at + end, crack_width, rise, dotio::state_color::floor);
        draw_gift_mark(*crate.gift, at, crate_mark_reach, {solid_height::crate, 2 * step});
    }
    float distinct_step() const {
        return kinetra::distinct_height_in_view_heights *
               runtime_.camera.world_length(runtime_.camera.viewport.y);
    }
    void draw_gift_mark(dotio::GiftKind kind, Vec2 at, float reach, SolidHeight rise) const {
        const auto color = traits_of(kind).color;
        const auto solids = runtime_.solids();
        switch (kind) {
        case dotio::GiftKind::mana: {
            const std::array<Vec2, 4> diamond{at + Vec2{0, -reach}, at + Vec2{0.72f * reach, 0},
                                              at + Vec2{0, reach}, at + Vec2{-0.72f * reach, 0}};
            solids.polygon(diamond, rise, color);
            break;
        }
        case dotio::GiftKind::health:
            solids.line(at - Vec2{0.75f * reach, 0}, at + Vec2{0.75f * reach, 0}, 0.52f * reach, rise, color);
            solids.line(at - Vec2{0, 0.75f * reach}, at + Vec2{0, 0.75f * reach}, 0.52f * reach, rise, color);
            break;
        }
    }
    void draw_arrow(const dotio::Arrow &arrow, kinetra::Color color) const {
        const auto start = to_world(arrow.body.position),
                   end = to_world(arrow.body.position -
                                  kinetra::normalized(arrow.body.velocity) * arrow_length);
        const Vec2 half{std::abs(end.x - start.x) / 2 + arrow_width / 2,
                        std::abs(end.y - start.y) / 2 + arrow_width / 2};
        if (visible((start + end) / 2, half))
            runtime_.solids().line(start, end, arrow_width, arrow_rise, color);
    }
};

Color color_of_state(dotio::Enemy &enemy) {
    return enemy.state_traits().color;
}
Vec2 share_arrow(Vec2 value, float limit) {
    return to_world(kinetra::arrow_vector(value, limit, from_world({arrow_reference, 0}).x));
}
constexpr Color limit_ring_color{1, 1, 1, 0.35f};
constexpr Color prop_vector_color{1, 0.8f, 0.2f};
struct ForceArrow {
    Vec2 vector;
    Color color;
    const kinetra::ArrowStyle *style;
};
std::vector<ForceArrow> force_arrows(dotio::Enemy &enemy, const Layers &layers) {
    std::vector<ForceArrow> arrows;
    const float limit = enemy.steering_limit();
    const auto add = [&](Vec2 force, Color color, const kinetra::ArrowStyle &style) {
        arrows.push_back({share_arrow(force, limit), color, &style});
    };
    if (layers.shows(Layer::result_force))
        add(enemy.steering() + enemy.separation(), layer_color::result_force, kinetra::result_arrow);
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
constexpr Vec2 wall_half{2, 2};
void for_each_wall(dotio::Simulation &world, const SceneCamera &eye,
                   const std::function<void(Vec2, int, int)> &wall) {
    const auto &camera = eye.camera();
    Vec2 first = camera.screen_to_world({0, 0}), last = camera.screen_to_world(camera.viewport);
    if (eye.view().mode != ViewMode::flat) {
        const Aabb floor = visible_floor(eye, solid_height::wall);
        first = {floor.min.x, floor.max.y};
        last = {floor.max.x, floor.min.y};
    }
    const auto top_left = from_world(first), bottom_right = from_world(last);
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
constexpr std::array<std::string_view, 3> bar_labels{"HEALTH", "MANA", "BULLET SPEED"};
constexpr std::array<std::string_view, 3> bar_cards{"dotio.hud.health", "dotio.hud.mana",
                                                    "dotio.hud.bullet_speed"};
}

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

namespace {
class WorldDrawing {
  public:
    WorldDrawing(Runtime &runtime, Application &application, SceneView view, float player_scale,
                 const Ghost *ghost)
        : runtime_(runtime), application_(application), world_(application.simulation()),
          layers_(application.layers), eye_(runtime.camera, view), renderer_(runtime, eye_),
          player_scale_(player_scale), ghost_(ghost), offset_(world_.world_offset()),
          player_top_speed_(world_.get_player().settling_speed(world_.get_player().speed)),
          debug_(application.debug), aids_(debug_ && layers_.selected(Layer::aids)) {
        if (aids_ && layers_.selected(Layer::encounter))
            plans_ = world_.passing_plans();
        if (debug_ && layers_.selected(Layer::plan))
            pursuit_ = plan_tracks(world_);
    }

    void draw() const {
        {
            const auto scene = runtime_.scene(eye_.view());
            for (const Run run : drawing_runs(eye_.view())) {
                draw_walls(run);
                if (run.floor)
                    draw_under_bodies();
                draw_cages(run);
                draw_gifts(run);
                draw_crates(run);
                if (ghost_ && run.floor)
                    draw_ghost_trail(runtime_, *ghost_, offset_);
                if (ghost_ && run.solids)
                    draw_ghost_body(runtime_, *ghost_, offset_);
                if (ghost_ && run.over)
                    draw_ghost_ring(runtime_, *ghost_, offset_);
                draw_bodies(run);
                if (run.over)
                    draw_over_bodies();
            }
        }
        if (!debug_)
            return;
        draw_plan_rounds(runtime_, eye_, pursuit_);
        auto &enemies = world_.get_enemies();
        const bool flat = renderer_.flat();
        if (flat)
            for (auto &enemy : enemies) {
                {
                    const auto scene = runtime_.scene(eye_.view());
                    draw_marks(enemy);
                }
                draw_label(enemy);
            }
        {
            const auto scene = runtime_.scene(eye_.view());
            if (!flat)
                for (auto &enemy : enemies)
                    draw_marks(enemy);
            draw_last_marks();
        }
        if (!flat)
            for (auto &enemy : enemies)
                draw_label(enemy);
    }

  private:
    bool shows_path(const dotio::Enemy &enemy) const {
        return debug_ && enemy.is_active && !enemy.frozen &&
               ((layers_.shows(Layer::wander_paths) && enemy.is<Wander>()) ||
                (layers_.shows(Layer::pursue_paths) && (enemy.is<Pursue>() || enemy.is<Hunt>())) ||
                (layers_.shows(Layer::kamikaze_paths) && enemy.is<Kamikaze>()) ||
                (layers_.shows(Layer::recover_paths) && enemy.is<Recover>()));
    }
    void draw_path(Vec2 start, std::span<const Vec2> route, Color color) const {
        kinetra_lab::draw_route(runtime_, start, route, color, [](Vec2 point) { return to_world(point); });
    }
    void draw_arrow(Vec2 position, Vec2 vector, Color color, const kinetra::ArrowStyle &style) const {
        kinetra::draw_debug_arrow(runtime_, to_world(position), vector, arrow_reference, color, style);
    }
    struct Partner {
        const dotio::PhysicsObject *body;
        float top;
    };
    std::optional<Partner> partner_of(std::size_t slot) const {
        auto &enemies = world_.get_enemies();
        for (const auto &plan : plans_)
            for (std::size_t side = 0; side < 2; ++side)
                if (plan.movers[side] == slot) {
                    const auto other = plan.movers[1 - side];
                    if (other < enemies.get_size())
                        return Partner{&enemies[other], standing_height(enemies[other])};
                    return Partner{&world_.get_player(), solid_height::player};
                }
        return std::nullopt;
    }

    void draw_walls(Run run) const {
        const bool shapes = run.over && debug_ && layers_.selected(Layer::collision_shapes);
        if (!run.solids && !shapes)
            return;
        const int row_offset = int(std::lround(offset_.y / dotio::Grid::cell_size));
        const int column_offset = int(std::lround(offset_.x / dotio::Grid::cell_size));
        for_each_wall(world_, eye_, [&](Vec2 center, int row, int column) {
            if (run.solids)
                runtime_.solids().box(center, wall_half, 0, {0, solid_height::wall},
                                      wall_color(row + row_offset, column + column_offset));
            if (shapes) {
                const auto on_top = runtime_.raised(solid_height::wall);
                draw_debug_box(runtime_, center, wall_half, 0, {0.6f, 0.8f, 1});
            }
        });
    }

    void draw_under_bodies() const {
        draw_plan_lines(runtime_, pursuit_);
        auto &enemies = world_.get_enemies();
        for (auto &enemy : enemies)
            if (shows_path(enemy))
                draw_path(enemy.body.position, enemy.route.route(), color_of_state(enemy));
        const float aid_width = runtime_.camera.world_length(2);
        for (std::size_t slot = 0; aids_ && slot < enemies.get_size(); ++slot) {
            auto &enemy = enemies[slot];
            if (layers_.selected(Layer::trail))
                if (const auto *trail = application_.trail(slot))
                    kinetra::draw_debug_trail(runtime_, *trail, layer_color::trail, 2,
                                              [&](Vec2 point) { return to_world(point - offset_); });
            if (!enemy.is_active || !enemy.aided)
                continue;
            if (layers_.selected(Layer::sensing)) {
                const float cell = dotio::Grid::cell_size;
                for (const auto &entry : enemy.sensed_cells())
                    draw_debug_box(runtime_,
                                   to_world(dotio::Grid::origin +
                                            Vec2{float(entry.column) + 0.5f, float(entry.row) + 0.5f} * cell),
                                   Vec2{cell, cell} / 50, 0, layer_color::sensing);
                for (const auto &contact : enemy.contacts())
                    draw_debug_circle(runtime_, to_world(contact.position), world_length(contact.radius),
                                      layer_color::sensing);
            }
            if (const auto partner = layers_.selected(Layer::encounter) ? partner_of(slot) : std::nullopt)
                runtime_.renderer().line(to_world(enemy.body.position),
                                         to_world(partner->body->body.position), aid_width,
                                         layer_color::encounter);
        }
    }

    void draw_cages(Run run) const {
        if (!run.solids)
            return;
        for (const auto &cage : world_.cages().all())
            renderer_.draw_cage(cage);
    }

    void draw_gifts(Run run) const {
        if (!run.solids)
            return;
        for (const auto &gift : world_.gifts())
            renderer_.draw_gift(gift);
    }

    void draw_crates(Run run) const {
        for (const auto &prop : world_.get_objects()) {
            if (run.solids) {
                renderer_.draw_circle(prop.body.position, prop.body.radius, {0, solid_height::crate},
                                      crate_color);
                renderer_.draw_cracks(prop);
            }
            if (run.over && debug_ && layers_.selected(Layer::collision_shapes)) {
                const auto on_top = runtime_.raised(solid_height::crate);
                draw_debug_circle(runtime_, to_world(prop.body.position), world_length(prop.body.radius),
                                  {1, 0.8f, 0.2f});
            }
        }
    }

    float arrived_share(std::size_t slot) const {
        const auto passed = renderer_.flat() ? std::nullopt : application_.seconds_since_arrival(slot);
        const double wanted = kinetra::transition_seconds(arrival_seconds, runtime_.theme().motion);
        return passed && *passed < wanted ? kinetra::ease_out_cubic(float(*passed / wanted)) : 1;
    }

    void draw_bodies(Run run) const {
        if (!run.solids && !run.over)
            return;
        auto &enemies = world_.get_enemies();
        for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
            auto &enemy = enemies[slot];
            if (!enemy.is_active)
                continue;
            const bool own = debug_ || enemy.is<dotio::Kamikaze>();
            if (run.solids && enemy.hunter()) {
                const float grown = arrived_share(slot);
                renderer_.draw_hunter(enemy, grown, standing_height(enemy) * grown);
            } else if (run.solids) {
                const float grown = arrived_share(slot);
                const float radius = enemy.body.radius * grown, top = standing_height(enemy) * grown;
                renderer_.draw_circle(enemy.body.position, radius, {0, top},
                                      own ? enemy.state_traits().color : dotio::state_color::attack);
                renderer_.draw_glyph(own ? enemy.state_traits().glyph : dotio::Attack::traits.glyph,
                                     enemy.body.position, radius, top);
                if (enemy.elite())
                    renderer_.draw_elite_marks(enemy, radius, top);
            }
            if (run.over && shows_path(enemy)) {
                const float path_width = runtime_.camera.world_length(kinetra_lab::route_line_pixels);
                const auto start =
                    kinetra::polyline_within(enemy.body.position, enemy.route.route(),
                                             enemy.body.radius - from_world({path_width / 2, 0}).x);
                const auto on_top = runtime_.raised(standing_height(enemy));
                draw_path(start.front(), std::span(start).subspan(1), color_of_state(enemy));
            }
        }
        if (!run.solids)
            return;
        for (auto &arrow : world_.get_arrows())
            if (arrow.is_active)
                renderer_.draw_arrow(arrow, {1.0f, 0.8f, 0.8f, 1.0f});
        for (auto &bolt : world_.get_bolts())
            if (bolt.is_active)
                renderer_.draw_circle(bolt.body.position, dotio::Bolt::radius, bolt_rise,
                                      {1.0f, 0.3f, 0.0f, 1.0f});
        for (auto &bolt : world_.get_ally_bolts())
            if (bolt.is_active)
                renderer_.draw_circle(bolt.body.position, dotio::Bolt::radius, bolt_rise, ally_color::ally);
        if (world_.ally().is_active)
            renderer_.draw_ally(world_.ally());
        const auto &player = world_.get_player();
        renderer_.draw_circle(player.body.position, player.body.radius * player_scale_,
                              {0, solid_height::player}, player_color);
    }

    void draw_over_bodies() const {
        auto &enemies = world_.get_enemies();
        const bool vectors = debug_ && layers_.selected(Layer::velocity);
        const bool forces = debug_ && layers_.selected(Layer::forces);
        const bool wanted = aids_ && layers_.selected(Layer::wanted);
        const auto enemy_arrow = [](dotio::Enemy &enemy, Vec2 velocity) {
            return share_arrow(velocity, enemy.settling_speed(enemy.steering_limit()));
        };
        if (vectors) {
            for (const auto &prop : world_.get_objects()) {
                const auto on_top = runtime_.raised(solid_height::crate);
                draw_arrow(prop.body.position, share_arrow(prop.body.velocity, player_top_speed_),
                           prop_vector_color, kinetra::velocity_arrow);
            }
            for (auto &enemy : enemies)
                if (enemy.is_active) {
                    const auto on_top = runtime_.raised(standing_height(enemy));
                    draw_arrow(enemy.body.position, enemy_arrow(enemy, enemy.body.velocity),
                               layer_color::vectors, kinetra::velocity_arrow);
                }
            if (const auto &ally = world_.ally(); ally.is_active) {
                const auto on_top = runtime_.raised(solid_height::ally);
                draw_arrow(ally.body.position,
                           share_arrow(ally.body.velocity, ally.settling_speed(dotio::Ally::force)),
                           layer_color::vectors, kinetra::velocity_arrow);
            }
            const auto &player = world_.get_player();
            const auto on_top = runtime_.raised(solid_height::player);
            draw_arrow(player.body.position, share_arrow(player.body.velocity, player_top_speed_),
                       layer_color::vectors, kinetra::velocity_arrow);
        }
        for (auto &enemy : enemies) {
            if (!enemy.is_active)
                continue;
            const auto on_top = runtime_.raised(standing_height(enemy));
            if (forces)
                for (const auto &force : force_arrows(enemy, layers_))
                    draw_arrow(enemy.body.position, force.vector, force.color, *force.style);
            if (wanted && enemy.aided)
                draw_arrow(enemy.body.position, enemy_arrow(enemy, enemy.wanted()), layer_color::wanted,
                           kinetra::velocity_arrow);
        }
        for (std::size_t slot = 0; aids_ && layers_.selected(Layer::encounter) && slot < enemies.get_size();
             ++slot)
            if (enemies[slot].is_active && enemies[slot].aided)
                if (const auto partner = partner_of(slot)) {
                    const auto &body = partner->body->body;
                    const auto on_top = runtime_.raised(partner->top);
                    draw_debug_circle(runtime_, to_world(body.position), world_length(body.radius) + 0.1f,
                                      layer_color::encounter);
                }
        draw_plan_rings(runtime_, pursuit_);
        if (const auto *enemy = application_.selected_enemy()) {
            const auto on_top = runtime_.raised(standing_height(*enemy));
            draw_debug_circle(runtime_, to_world(enemy->body.position),
                              world_length(enemy->body.radius) + 0.1f, {1, 1, 0});
            if (vectors || forces || wanted)
                draw_debug_circle(runtime_, to_world(enemy->body.position), arrow_reference,
                                  limit_ring_color);
        }
    }

    void draw_marks(const dotio::Enemy &enemy) const {
        if (!enemy.is_active)
            return;
        const auto position = to_world(enemy.body.position);
        const auto on_top = runtime_.raised(standing_height(enemy));
        if (layers_.selected(Layer::active_agents) && !enemy.frozen)
            runtime_.renderer().circle(position, 0.18f, {1, 1, 0});
        if (layers_.selected(Layer::collision_shapes))
            draw_debug_circle(runtime_, position, world_length(enemy.body.radius), layer_color::collisions);
    }

    void draw_label(dotio::Enemy &enemy) const {
        if (!enemy.is_active || !layers_.selected(Layer::ai_states))
            return;
        const auto position = to_world(enemy.body.position);
        const auto &camera = runtime_.camera;
        const Vec3 top = kinetra::at_height(position, standing_height(enemy));
        const auto screen =
            renderer_.flat() ? std::optional{camera.world_to_screen(position)} : eye_.screen(top);
        if (!screen || screen->x < 0 || screen->y < 0 || screen->x >= camera.viewport.x ||
            screen->y >= camera.viewport.y)
            return;
        const float radius = world_length(enemy.body.radius) *
                             (renderer_.flat() ? camera.pixels_per_unit : eye_.pixels_per_unit(top));
        const std::string_view label = enemy.state_traits().label;
        const auto &look = runtime_.theme();
        const float width = ui::drawn_text_width(runtime_, look, ui::TextRole::body, label);
        const Vec2 origin = *screen + Vec2{-width / 2, -radius - 6 - 7};
        ui::draw_text(runtime_, look, ui::TextRole::body, label, origin, 1, color_of_state(enemy));
    }

    void draw_last_marks() const {
        if (layers_.selected(Layer::collision_shapes)) {
            {
                const auto &player = world_.get_player();
                const auto on_top = runtime_.raised(solid_height::player);
                draw_debug_circle(runtime_, to_world(player.body.position), world_length(player.body.radius),
                                  layer_color::collisions);
            }
            if (const auto &ally = world_.ally(); ally.is_active) {
                const auto on_top = runtime_.raised(solid_height::ally);
                draw_debug_circle(runtime_, to_world(ally.body.position), world_length(ally.body.radius),
                                  layer_color::collisions);
            }
            const auto on_top = runtime_.raised(bolt_rise.top());
            for (auto *bolts : {&world_.get_bolts(), &world_.get_ally_bolts()})
                for (const auto &bolt : *bolts)
                    if (bolt.is_active)
                        draw_debug_circle(runtime_, to_world(bolt.body.position),
                                          world_length(dotio::Bolt::radius), {1, 1, 0});
        }
        if (!layers_.selected(Layer::hiding_hits))
            return;
        for (auto &enemy : world_.get_enemies()) {
            if (!enemy.is_active || !enemy.is<Recover>())
                continue;
            kinetra::Vec2 hit{};
            if (world_.grid().is_intersecting_any_cell({enemy.body.position, enemy.target}, hit)) {
                runtime_.renderer().line(to_world(enemy.body.position), to_world(enemy.target), 0.04f,
                                         layer_color::hiding_hits);
                runtime_.renderer().circle(to_world(hit), 0.2f, {1, 1, 0});
            }
        }
    }

    Runtime &runtime_;
    Application &application_;
    Simulation &world_;
    const Layers &layers_;
    const SceneCamera eye_;
    const RuntimeRenderer renderer_;
    const float player_scale_;
    const Ghost *ghost_;
    const Vec2 offset_;
    const float player_top_speed_;
    const bool debug_, aids_;
    std::vector<kinetra::PassingPlanState> plans_;
    std::vector<PlanTrack> pursuit_;
};

void draw_world(Runtime &runtime, Application &application, SceneView view, float player_scale = 1,
                const Ghost *ghost = nullptr) {
    WorldDrawing(runtime, application, view, player_scale, ghost).draw();
}
}

Pointed pointed_at(Application &application, const Camera2D &camera, SceneView view, Vec2 pixel) {
    if (view.mode == ViewMode::flat) {
        const Vec2 floor = camera.screen_to_world(pixel);
        return {std::nullopt, floor, floor};
    }
    const Vec2 shift = drawn_camera_shift(application);
    Camera2D drawn = camera;
    drawn.position += shift;
    const PresentedPositions presented(application);
    auto pointed = pointed_at(application.simulation(), SceneCamera{drawn, view}, pixel);
    pointed.at = pointed.at - shift;
    pointed.aim = pointed.aim - shift;
    return pointed;
}

void render_world(Runtime &runtime, Application &application, SceneView view) {
    const auto shift = drawn_camera_shift(application);
    const PresentedPositions presented(application);
    const kinetra::ScopedCameraShift follow_drawn_body(runtime.camera, shift);
    runtime.begin(dotio::state_color::floor);
    draw_world(runtime, application, view);
}

namespace {
void draw_moments(Runtime &runtime, Simulation &world, const Feedback &feedback, SceneView view) {
    const auto scene = runtime.scene(view);
    const auto offset = world.world_offset();
    for (const auto &shown : feedback.rings()) {
        const auto on_top = runtime.raised(solid_height::enemy);
        kinetra::draw_pulse_ring(runtime, to_world(shown.at - offset),
                                 world_length(feedback_ring_radius) * shown.size, shown.pulse, shown.color);
    }
    if (feedback.shake().highlighted(runtime.theme().motion)) {
        const auto &player = world.get_player();
        const float width = runtime.camera.world_length(kinetra::highlight_width(runtime.theme()));
        const auto on_top = runtime.raised(solid_height::player);
        draw_debug_circle(runtime, to_world(player.body.position),
                          world_length(player.body.radius) + 2 * width, feedback_color::hurt);
    }
}

struct LabelPlace {
    Vec2 line;
    float scale;
};
std::optional<LabelPlace> label_above(Runtime &runtime, const Simulation &world, SceneView view, Vec2 place,
                                      float reach) {
    const SceneCamera eye{runtime.camera, view};
    const Vec3 at = kinetra::at_height(to_world(place - world.world_offset()), 0);
    const auto on_screen = eye.screen(at);
    if (!on_screen)
        return std::nullopt;
    const auto &viewport = runtime.camera.viewport;
    return LabelPlace{*on_screen - Vec2{0, world_length(reach) * eye.pixels_per_unit(at)},
                      std::min({2.f, viewport.x / 270, viewport.y / 240})};
}

void draw_cage_label(Runtime &runtime, const Simulation &world, const Feedback &feedback, SceneView view) {
    const auto &label = feedback.cage();
    if (!label.pop.started())
        return;
    if (const auto place = label_above(runtime, world, view, label.at, 1.5f * Cages::radius))
        kinetra::draw_text_pop(runtime, one_ally_text, place->line, place->scale, ally_color::ally, label.pop,
                               {.outline = dotio::state_color::floor});
}

void draw_gift_label(Runtime &runtime, const Simulation &world, const Feedback &feedback, SceneView view) {
    const auto &label = feedback.gift();
    if (!label.pop.started())
        return;
    const auto place = label_above(runtime, world, view, label.at, 2 * Pickups::radius);
    if (!place)
        return;
    auto [line, scale] = *place;
    for (const auto kind : dotio::gift_kinds) {
        const int gifts = label.taken[static_cast<std::size_t>(kind)];
        if (gifts == 0)
            continue;
        kinetra::draw_text_pop(runtime, dotio::taken_text(kind, gifts), line, scale, traits_of(kind).color,
                               label.pop, {.outline = dotio::state_color::floor});
        line.y -= gift_line_heights * kinetra::font::cap_height * scale;
    }
}
}

namespace {
std::string shown_standing(const Ghost &ghost, const Feedback *feedback, const Simulation &world) {
    const bool taken =
        (feedback && feedback->pop().started()) || (world.hunts().call() && !world.round_over());
    return taken ? std::string() : ghost_standing(ghost.kills_ahead());
}

GhostText ghost_line_place(Application &application, const ui::Theme &theme, const Camera2D &camera,
                           float text_width, bool inspecting, const ui::TouchControls<Action> *controls,
                           const HudPlaces &places, SceneView view) {
    const auto place = moment_text_layout(application, theme, camera, text_width, inspecting, controls,
                                          places, view, ghost_text);
    const Vec2 size = Vec2{text_width, font::cap_height} * place.scale;
    return {{place.center - size / 2, size}, place.scale};
}
}

void render(Runtime &runtime, Application &application, const SettingsOverlay &settings,
            const DebugMenu &menu, const InspectorView *inspector,
            const std::function<void(const Camera2D &)> &on_top, const ui::TouchControls<Action> *controls,
            const HudPlaces &places, const Feedback *feedback, SceneView view, const Ghost *ghost) {
    auto &world = application.simulation();
    const auto shift = drawn_camera_shift(application);
    const auto snapshot = inspector && !settings.visible() ? application.inspect_enemy() : std::nullopt;
    const PresentedPositions presented(application);
    const kinetra::ScopedCameraShift follow_drawn_body(runtime.camera, shift);
    runtime.begin(dotio::state_color::floor);
    if (feedback) {
        const auto &theme = runtime.theme();
        {
            const kinetra::ScopedShake shaken(runtime, feedback->shake());
            draw_world(runtime, application, view, feedback->swell().scale(theme.motion), ghost);
            draw_moments(runtime, world, *feedback, view);
        }
        auto hurt = feedback_color::hurt;
        hurt.a = kinetra::feedback_playful.flash_opacity;
        kinetra::draw_flash(runtime, feedback->flash(), hurt, {{0, 0}, runtime.camera.viewport});
        draw_gift_label(runtime, world, *feedback, view);
        draw_cage_label(runtime, world, *feedback, view);
        if (feedback->pop().started()) {
            const auto place = moment_text_layout(application, theme, runtime.camera,
                                                  kinetra::drawn_text_width(runtime, feedback->text()),
                                                  snapshot.has_value(), controls, places, view);
            kinetra::draw_text_pop(runtime, feedback->text(), place.center, place.scale, theme.colors.bright,
                                   feedback->pop(), {.outline = dotio::state_color::floor},
                                   theme.colors.accent);
        }
    } else {
        draw_world(runtime, application, view, 1, ghost);
    }
    if (ghost && ghost->shown()) {
        draw_ghost_label(runtime, *ghost, world.world_offset(), view);
        const auto standing = shown_standing(*ghost, feedback, world);
        if (!standing.empty()) {
            const auto place = ghost_line_place(application, runtime.theme(), runtime.camera,
                                                kinetra::drawn_text_width(runtime, standing),
                                                snapshot.has_value(), controls, places, view);
            kinetra::draw_text(runtime, standing, place.area.corner, place.scale,
                               ghost->kills_ahead() > 0 ? ghost_ahead_color : ghost_behind_color,
                               {.outline = dotio::state_color::floor, .outline_width = ghost_outline});
        }
    }
    const auto &player = world.get_player();
    const auto hud = hud_layout(application, runtime.camera.viewport, controls, places);
    const std::array values{player.health / player.max_health, player.mana / player.max_mana,
                            static_cast<float>(player.kills - 1) / player.max_bullet_kills};
    {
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
    ui::draw_status_strip(runtime, runtime.theme(), hud.statistics, hud.strip, hud.statistics_scale);
    if (controls)
        controls->draw(runtime, runtime.theme());
    draw_map(runtime, application, snapshot.has_value(), places, map_style, view);
    if (!settings.visible())
        draw_hud_grips(runtime, application, snapshot.has_value(), controls, places);
    if (const auto warning = hunter_warning(
            application, runtime.theme(), runtime.camera,
            [&runtime](std::string_view text) { return kinetra::drawn_text_width(runtime, text); },
            snapshot.has_value(), controls, places, view, feedback))
        draw_hunter_warning(runtime, *warning);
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

namespace {

std::vector<ui::StatusRow> statistics_rows(Application &application) {
    std::vector<ui::StatusRow> rows;
    if (application.debug) {
        const auto counts = application.agent_counts();
        rows.push_back(
            {{"Agents", std::to_string(counts.loaded)}, {"Active", std::to_string(counts.active)}});
    }
    const auto &time = application.time();
    rows.push_back({{"FPS", std::to_string(int(application.frame_rate.rate()))},
                    kinetra_lab::ups_item(application.update_rate.rate(), time.rate(double(application.ups))),
                    {"TPS", std::to_string(int(application.decision_rate.rate()))}});
    if (time.speed() != 1)
        rows.back().push_back({"Speed", std::string(time.speed_label())});
    return rows;
}

bool overlap(const ui::Rect &a, const ui::Rect &b) {
    const auto box = [](const ui::Rect &rect) { return kinetra::Aabb{rect.corner, rect.corner + rect.size}; };
    return box(a).overlaps(box(b));
}

}

HudLayout hud_layout(Application &application, Vec2 viewport, const ui::TouchControls<Action> *controls,
                     const HudPlaces &places) {
    HudLayout hud;
    const float window_scale = std::min({2.f, viewport.x / 270, viewport.y / 240});
    hud.scale = window_scale;
    const bool touch = controls && controls->shown();
    const auto span = touch ? controls->free_span(viewport) : ui::FreeSpan{0, viewport.x};
    float controls_top = viewport.y;
    if (touch)
        for (const auto &state : controls->states())
            controls_top = std::min(controls_top, state.center.y - state.radius);
    const float grip = hud_grip_size(viewport);
    if (touch)
        hud.scale = std::min(hud.scale, std::max(0.f, span.width() - grip) / 200);
    const float grip_shift = touch ? grip / 2 : grip;
    for (std::size_t i = 0; i < hud.bars.size(); ++i) {
        const float y = viewport.y - (62.f - static_cast<float>(i) * 18) * hud.scale;
        const float x = (touch ? (span.left + span.right) / 2 - 92 * hud.scale : 8 * hud.scale) + grip_shift;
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
    hud.statistics = statistics_rows(application);
    hud.statistics_scale = std::min(hud::text_scale, window_scale);
    const auto look = dotio::theme();
    const float start = touch ? std::min(hud.bars_group.left(), viewport.x / 2) : hud::margin;
    const float bottom = touch ? controls_top - hud::margin : viewport.y - hud::margin;
    const auto strip_at = [&](Vec2 bottom_left) {
        return ui::status_strip_layout(look, hud.statistics, bottom_left, viewport.x - hud::margin - start,
                                       hud.statistics_scale);
    };
    hud.strip = strip_at({start, bottom});
    const float strip_left = touch ? start : viewport.x - hud::margin - hud.strip.panel.size.x;
    hud.strip = strip_at({strip_left, bottom});
    if (overlap(hud.strip.panel, hud.bars_group)) {
        const Vec2 above{strip_left, hud.bars_group.top() - hud::margin};
        hud.strip = strip_at(above);
        const float room = above.y - hud_bounds(viewport).top();
        if (hud.strip.panel.size.y > room) {
            hud.statistics_scale *= room / hud.strip.panel.size.y;
            hud.strip = strip_at(above);
        }
        const auto map = map_layout(application, look, viewport, false, places).corner;
        if (map && overlap(hud.strip.panel, *map)) {
            const float beside = map->left() - hud::margin - hud.strip.panel.size.x;
            if (beside >= hud::margin)
                hud.strip = strip_at({beside, above.y});
        }
    }
    return hud;
}

MomentTextLayout moment_text_layout(Application &application, const ui::Theme &theme, const Camera2D &camera,
                                    float text_width, bool inspecting,
                                    const ui::TouchControls<Action> *controls, const HudPlaces &places,
                                    SceneView view, MomentTextStyle style) {
    constexpr float widest_share = 0.6f, row_step = 4;
    const Vec2 viewport = camera.viewport;
    const float window_scale = std::min({2.f, viewport.x / 270, viewport.y / 240});
    const float scale = text_width > 0
                            ? std::min(style.scale * window_scale, widest_share * viewport.x / text_width)
                            : style.scale * window_scale;
    const Vec2 size = Vec2{text_width, font::cap_height} * scale;
    const float gap = theme.metrics.padding * window_scale;

    std::vector<ui::Rect> taken;
    const auto hud = hud_layout(application, viewport, controls, places);
    taken.push_back(hud.bars_group);
    taken.push_back(hud.strip.panel);
    if (const auto corner = map_layout(application, theme, viewport, inspecting, places).corner)
        taken.push_back(*corner);
    const auto &body = application.simulation().get_player().body;
    const float reach = world_length(body.radius) * (1 + feedback_playful.pulse_growth);
    if (view.mode == ViewMode::flat) {
        const Vec2 player = camera.world_to_screen(to_world(body.position));
        const float pixels = reach * camera.pixels_per_unit;
        taken.push_back({player - Vec2{pixels, pixels}, Vec2{2 * pixels, 2 * pixels}});
    } else {
        const Vec2 player = to_world(body.position);
        taken.push_back(screen_bounds(SceneCamera{camera, view},
                                      Aabb{player, player}.expanded({reach, reach}), 0, solid_height::player)
                            .value_or(ui::Rect{}));
    }

    const auto free = [&](float y) {
        const ui::Rect text{Vec2{viewport.x / 2, y} - size / 2 - Vec2{gap, gap},
                            size + Vec2{2 * gap, 2 * gap}};
        return std::ranges::none_of(taken, [&](const ui::Rect &other) {
            return other.size.x > 0 && other.size.y > 0 && text.left() < other.right() &&
                   other.left() < text.right() && text.top() < other.bottom() && other.top() < text.bottom();
        });
    };
    const float highest =
        std::max(SettingsOverlay::toolbar_height + gap + size.y / 2, style.highest_share * viewport.y);
    const float lowest = std::max(highest, viewport.y / 3 - size.y / 2);
    for (float y = highest; y <= lowest; y += row_step)
        if (free(y))
            return {{viewport.x / 2, y}, scale};
    return {{viewport.x / 2, lowest}, scale};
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
    if (enemy.is<Hunt>())
        return "dotio.object.hunter";
    return "dotio.state.kamikaze";
}

void explain_screen(ui::Frame &frame, Application &application, const SettingsOverlay &settings,
                    const DebugMenu &menu, const InspectorView *inspector, const Camera2D &camera,
                    const ui::TouchControls<Action> *controls, const HudPlaces &places, SceneView view,
                    const Ghost *ghost, const Feedback *feedback) {
    auto &world = application.simulation();
    const auto circle = [&frame](Vec2 center, float radius, SolidHeight rise, std::string_view card) {
        const std::array core{to_world(center)};
        frame.explain_world(core, world_length(radius), rise, card);
    };
    {
        const PresentedPositions presented(application);
        for_each_wall(world, SceneCamera{camera, view}, [&frame](Vec2 center, int, int) {
            const std::array core{center + Vec2{-wall_half.x, -wall_half.y},
                                  center + Vec2{wall_half.x, -wall_half.y}, center + wall_half,
                                  center + Vec2{-wall_half.x, wall_half.y}};
            frame.explain_world(core, 0, {0, solid_height::wall}, "dotio.object.wall");
        });
        for (const auto &gift : world.gifts())
            circle(gift.position, gift.radius(), gift_rise,
                   gift.large                    ? "dotio.object.large_gift"
                   : gift.kind == GiftKind::mana ? "dotio.object.gift_mana"
                                                 : "dotio.object.gift_health");
        for (const auto &cage : world.cages().all())
            circle(cage.position, Cages::radius, cage_rise, "dotio.object.cage");
        for (const auto &prop : world.get_objects())
            circle(prop.body.position, prop.body.radius, {0, solid_height::crate},
                   prop.gift ? "dotio.object.cracked_crate" : "dotio.object.crate");
        if (ghost)
            explain_ghost(frame, *ghost, world.world_offset());
        for (auto &enemy : world.get_enemies())
            if (enemy.is_active) {
                const float top = standing_height(enemy);
                if (enemy.elite())
                    circle(enemy.body.position,
                           enemy.body.radius + from_world({elite_dot_reach + elite_dot_radius, 0}).x,
                           {top - elite_mark_height, elite_mark_height}, "dotio.object.elite");
                circle(enemy.body.position, enemy.hunter() ? hunter_ring_radius : enemy.body.radius, {0, top},
                       state_card(enemy));
            }
        for (auto &arrow : world.get_arrows())
            if (arrow.is_active) {
                const std::array core{
                    to_world(arrow.body.position),
                    to_world(arrow.body.position - kinetra::normalized(arrow.body.velocity) * 30.0f)};
                frame.explain_world(core, 0.1f, arrow_rise, "dotio.object.arrow");
            }
        for (auto &bolt : world.get_bolts())
            if (bolt.is_active)
                circle(bolt.body.position, dotio::Bolt::radius, bolt_rise, "dotio.object.bolt");
        for (auto &bolt : world.get_ally_bolts())
            if (bolt.is_active)
                circle(bolt.body.position, dotio::Bolt::radius, bolt_rise, "dotio.object.ally_bolt");
        if (const auto &ally = world.ally(); ally.is_active)
            circle(ally.body.position, ally_ring_radius, {0, solid_height::ally}, "dotio.object.ally");
        const auto &player = world.get_player();
        circle(player.body.position, player.body.radius, {0, solid_height::player}, "dotio.object.player");
    }
    const auto viewport = camera.viewport;
    const bool inspecting = inspector && !settings.visible() && application.inspect_enemy();
    const auto width = [&frame](std::string_view text) {
        return frame.runtime() ? kinetra::drawn_text_width(*frame.runtime(), text)
                               : kinetra::text_width(text);
    };
    if (ghost && ghost->shown()) {
        if (const auto label = ghost_label_place(SceneCamera{camera, view}, *ghost, world.world_offset(),
                                                 width(ghost_label(*ghost))))
            frame.explain(label->area, "dotio.object.best_run");
        if (const auto standing = shown_standing(*ghost, feedback, world); !standing.empty())
            frame.explain(ghost_line_place(application, frame.theme(), camera, width(standing), inspecting,
                                           controls, places, view)
                              .area,
                          "dotio.hud.best_run");
    }
    const auto hud = hud_layout(application, viewport, controls, places);
    for (std::size_t i = 0; i < hud.bars.size(); ++i)
        frame.explain(hud.bars[i], bar_cards[i]);
    for (std::size_t row = 0; row < hud.strip.rows.size(); ++row)
        for (const auto &place : hud.strip.rows[row])
            frame.explain(place.item,
                          row + 1 < hud.strip.rows.size() ? "dotio.hud.population" : "dotio.hud.rates");
    if (controls)
        controls->explain(frame,
                          std::array<std::string_view, 2>{"dotio.hud.move_stick", "dotio.hud.fire_stick"});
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
    if (const auto warning = hunter_warning(application, frame.theme(), camera, width, inspecting, controls,
                                            places, view, feedback))
        explain_hunter_warning(frame, *warning);
    if (menu.visible)
        menu.explain(frame, viewport, application.debug_entries(), "dotio.menu.panel");
    const auto snapshot = inspector && !settings.visible() ? application.inspect_enemy() : std::nullopt;
    kinetra::explain_inspector(
        frame, menu, viewport, inspector, snapshot ? &*snapshot : nullptr, application.frame_times,
        kinetra_lab::statistics_space,
        {.panel = "dotio.inspector.panel", .close = "dotio.inspector.close", .lock = "dotio.inspector.lock"},
        "dotio.hud.frame_times");
    settings.explain(frame, viewport,
                     kinetra::SettingsCards{.panel = "dotio.settings.panel",
                                            .settings_button = "dotio.settings.settings_button",
                                            .debug_button = "dotio.settings.debug_button",
                                            .gif_button = "dotio.settings.gif_button",
                                            .leave = "dotio.settings.difficulty",
                                            .resume = "dotio.settings.resume",
                                            .exit = "dotio.settings.exit"});
}

namespace {
std::string systems_off_text(const Application &application) {
    const auto off = application.systems_off();
    return off.empty() ? std::string() : " | " + kinetra::systems_off_line(off);
}

std::string speed_text(const Application &application) {
    const auto &time = application.time();
    return time.speed() == 1 ? std::string() : " " + std::string(time.speed_label());
}
}

std::string status_text(Application &application) {
    auto &player = application.simulation().get_player();
    return std::string(application.simulation().difficulty_settings().name) + " | " +
           std::string(application.paused() ? "PAUSED" : "playing") + speed_text(application) + " | health " +
           std::to_string(int(player.health)) + " | mana " + std::to_string(int(player.mana)) + " | kills " +
           std::to_string(player.kills - 1) + (application.debug ? " | DEBUG" : "") +
           (application.ghost ? " | GHOST" : "") + systems_off_text(application);
}
}
