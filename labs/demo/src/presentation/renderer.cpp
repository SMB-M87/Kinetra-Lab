#include "demo/presentation/renderer.h"
#include "demo/input/picking.h"
#include "demo/world/showcase.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/status.h"
#include <kinetra/runtime/body_view.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/effects.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/solids.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/inspector.h>
#include <kinetra/view/scene_camera.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace demo {
using namespace kinetra;
namespace {

enum class Bodies { fixed, moving };

constexpr Color limit_ring_color{1, 1, 1, 0.35f};

constexpr float aid_line_pixels = 2;

constexpr Color player_route_color{0.6f, 1, 0.3f};

constexpr float ring_width = 0.24f, door_width = 0.16f;
constexpr float ring_text_share = 0.8f;

void draw_polyline(Runtime &runtime, std::span<const Vec2> points, Color color) {
    if (!points.empty())
        kinetra_lab::draw_route(runtime, points.front(), points.subspan(1), color, std::identity{});
}

void draw_loop(Runtime &runtime, std::span<const Vec2> points, float width, Color color) {
    for (std::size_t i = 0; i + 1 < points.size(); ++i)
        runtime.renderer().line(points[i], points[i + 1], width, color);
    if (points.size() > 2)
        runtime.renderer().line(points.back(), points.front(), width, color);
}

void draw_ring(Runtime &runtime, Vec2 center, float radius, float part, float width, Color color) {
    constexpr int segments = 48;
    const Rotation step{radians(-360.f / segments)};
    const float end = part * segments;
    Vec2 arm{0, radius};
    for (int i = 0; float(i) < end; ++i) {
        const Vec2 next = rotated(arm, step);
        runtime.renderer().line(center + arm, center + lerp(arm, next, std::min(1.f, end - float(i))), width,
                                color);
        arm = next;
    }
}

void draw_door(Runtime &runtime, const Door &door) {
    const Color color = door.open ? rule_color::open : rule_color::shut;
    if (door.body.shape == Shape::circle)
        draw_ring(runtime, door.body.position, door.body.radius, 1, door_width, color);
    else
        draw_loop(runtime, convex_shape(door.body).core(), door_width, color);
}

void draw_showcase(Runtime &runtime, const Application &application, const Showcase &showcase) {
    const float width = runtime.camera.world_length(1);
    const auto agents = application.simulation().population().agents();
    for (std::size_t index = 0; index < showcase.agent_count(); ++index) {
        const auto stops = showcase.stops(index);
        draw_loop(runtime, stops, width, layer_color::showcase);
        for (const auto stop : stops)
            runtime.renderer().circle(stop, 3 * width, layer_color::showcase);
        if (const auto stop = showcase.stop(index))
            draw_debug_circle(runtime, *stop, 0.4f, layer_color::showcase);
    }
    for (std::size_t lure = 0; lure < showcase.lure_count(); ++lure) {
        draw_loop(runtime, showcase.lure_loop(lure), width, layer_color::showcase);
        runtime.renderer().circle(showcase.lure_position(lure), 0.3f, layer_color::showcase);
    }
    for (std::size_t index = 0; showcase.lure_count() > 0 && index < showcase.agent_count(); ++index) {
        const auto slot = showcase.slot_position(index);
        draw_debug_circle(runtime, slot, 0.25f, layer_color::showcase);
        if (index < agents.size() && agents[index].active())
            runtime.renderer().line(application.presented_pose(agents[index].body()).position, slot, width,
                                    layer_color::showcase);
    }
}

void draw_route(Runtime &runtime, Vec2 start, std::span<const Vec2> route, Color color) {
    kinetra_lab::draw_route(runtime, start, route, color, std::identity{});
    if (!route.empty())
        runtime.renderer().circle(route.back(), 0.2f, color);
}

void draw_collision_shape(Runtime &runtime, const Body &body) {
    if (body.shape == Shape::circle)
        draw_debug_circle(runtime, body.position, body.radius, layer_color::collisions);
    else if (body.shape == Shape::polygon) {
        for (std::size_t i = 0; i < body.vertices.size(); ++i)
            runtime.renderer().line(body.position + rotated(body.vertices[i], body.angle),
                                    body.position +
                                        rotated(body.vertices[(i + 1) % body.vertices.size()], body.angle),
                                    runtime.camera.world_length(1), layer_color::collisions);
    } else
        draw_debug_box(runtime, body.position, body.half_extents, body.angle, layer_color::collisions);
}

void draw_outline(Runtime &runtime, const Body &body, Color color) {
    if (body.shape == Shape::circle)
        draw_debug_circle(runtime, body.position, body.radius, color);
    else if (body.shape == Shape::polygon)
        for (std::size_t i = 0; i < body.vertices.size(); ++i)
            runtime.renderer().line(body.position + rotated(body.vertices[i], body.angle),
                                    body.position +
                                        rotated(body.vertices[(i + 1) % body.vertices.size()], body.angle),
                                    runtime.camera.world_length(2), color);
    else
        draw_debug_box(runtime, body.position, body.half_extents, body.angle, color);
}

constexpr float heading_width = 0.05f;
constexpr float heading_height = 0.02f;
constexpr Color heading_color{0.03f, 0.08f, 0.1f};

std::vector<std::optional<std::size_t>> groups_of(const Simulation &simulation) {
    std::vector<std::optional<std::size_t>> groups(simulation.bodies().moving_count());
    for (const auto &traveller : simulation.rules().travellers())
        groups[simulation.bodies().mover_index(traveller.body)] = traveller.rule;
    return groups;
}

Color body_color(const Body &body, bool is_player) {
    if (is_player)
        return motion_color::player;
    switch (body.motion) {
    case Motion::fixed:
        return motion_color::fixed;
    case Motion::controlled:
        return motion_color::controlled;
    case Motion::dynamic:
        break;
    }
    return motion_color::dynamic;
}

void draw_scene_body(Runtime &runtime, const Body &body, bool is_player, bool flat, Color color) {
    const float height = height_of(body, is_player);
    draw_body(runtime, body, {0, height}, color);
    if (body.motion == Motion::fixed)
        return;
    if (flat) {
        draw_heading(runtime, body, heading_width, heading_color);
        return;
    }
    runtime.solids().line(body.position, body.position + rotated({local_extents(body).x, 0}, body.angle),
                          heading_width, {height, heading_height}, heading_color);
}

std::string_view action_text(ActionResult result) {
    switch (result) {
    case ActionResult::none:
        return "";
    case ActionResult::walking:
        return "walking";
    case ActionResult::no_route:
        return "no route";
    case ActionResult::teleported:
        return "teleported";
    case ActionResult::teleport_blocked:
        return "teleport blocked";
    case ActionResult::agent_goals_set:
        return "agent goals set";
    }
    return "";
}

std::vector<BodyHandle> drawing_order(const Simulation &simulation) {
    std::vector<BodyHandle> drawn(simulation.bodies().movers().begin(), simulation.bodies().movers().end());
    drawn.insert(drawn.end(), simulation.streamer().handles().begin(), simulation.streamer().handles().end());
    return drawn;
}

}

namespace {
struct BodyParts {
    bool solids, marks;
};

class WorldDrawing {
  public:
    WorldDrawing(Runtime &runtime, const Application &application, const Layers &layers,
                 const FrameOverlays &overlays, SceneView view)
        : runtime_(runtime), application_(application), layers_(layers), overlays_(overlays),
          eye_(runtime.camera, view), drawn_(drawing_order(application.simulation())),
          groups_(groups_of(application.simulation())), rings_(entrance_rings(application.simulation())) {
        if (layers_.shows(Layer::paths)) {
            routes_.resize(simulation_.bodies().moving_count());
            routes_[simulation_.bodies().mover_index(player_)] = simulation_.walker().route();
            for (const auto &agent : simulation_.population().agents())
                if (agent.active())
                    routes_[simulation_.bodies().mover_index(agent.body())] = agent.route();
        }
    }

    void draw() const {
        if (flat())
            draw_in_order();
        else
            draw_by_height();
    }

  private:
    void draw_in_order() const {
        {
            const auto scene = runtime_.scene(eye_.view());
            draw_unloaded_terrain();
            draw_bodies(Bodies::fixed, {true, true});
            draw_under_bodies();
            draw_bodies(Bodies::moving, {true, true});
            draw_arrows();
        }
        draw_encounters();
        draw_entrance_numbers();
        const auto scene = runtime_.scene(eye_.view());
        draw_ranges();
        draw_over_bodies();
    }

    void draw_by_height() const {
        {
            const auto scene = runtime_.scene(eye_.view());
            draw_under_bodies();
            draw_ranges();
            draw_unloaded_terrain();
            draw_bodies(Bodies::fixed, {true, false});
            draw_bodies(Bodies::moving, {true, false});
            draw_bodies(Bodies::fixed, {false, true});
            draw_bodies(Bodies::moving, {false, true});
            draw_arrows();
        }
        draw_encounters();
        draw_entrance_numbers();
        const auto scene = runtime_.scene(eye_.view());
        draw_over_bodies();
    }

    struct ForceArrow {
        Vec2 vector;
        Color color;
        const kinetra::ArrowStyle *style;
    };

    bool flat() const { return eye_.view().mode == ViewMode::flat; }
    const World &world() const { return simulation_.bodies().world(); }
    Vec2 position(BodyHandle handle) const { return application_.presented_pose(handle).position; }
    float top(BodyHandle handle) const { return height_of(world().body(handle), handle == player_); }
    bool in_view(const Body &body) const { return simulation_.view().overlaps(bounds(body)); }
    Color route_color(BodyHandle body) const {
        return body == player_ ? player_route_color : layer_color::paths;
    }
    const MotionAids *aided(BodyHandle body) const {
        return layers_.shows(Layer::aids) ? simulation_.record().aids(body) : nullptr;
    }
    Vec2 velocity_arrow_of(Vec2 velocity) const {
        return kinetra::arrow_vector(velocity, application_.tuning().motion.max_speed, arrow_reference);
    }

    Body presented(BodyHandle handle, const Body &body) const {
        if (body.motion == Motion::fixed)
            return body;
        Body shown = body;
        const auto pose = application_.presented_pose(handle);
        shown.position = pose.position;
        shown.angle = pose.angle;
        return shown;
    }

    std::vector<ForceArrow> forces_of(BodyHandle body) const {
        std::vector<ForceArrow> arrows;
        const auto *forces = layers_.shows(Layer::forces) ? simulation_.record().forces(body) : nullptr;
        if (!forces)
            return arrows;
        const auto add = [&](Vec2 force, Color color, const kinetra::ArrowStyle &style) {
            arrows.push_back(
                {kinetra::arrow_vector(force, application_.tuning().motion.max_acceleration, arrow_reference),
                 color, &style});
        };
        if (layers_.shows(Layer::result))
            add(forces->acceleration, layer_color::result_force, kinetra::result_arrow);
        if (layers_.shows(Layer::seek))
            add(forces->seek, layer_color::seek_force, kinetra::force_arrow);
        if (layers_.shows(Layer::avoidance))
            add(forces->avoidance, layer_color::avoidance_force, kinetra::force_arrow);
        if (layers_.shows(Layer::separation) && !simulation_.reciprocal_avoidance())
            add(forces->separation, layer_color::separation_force, kinetra::force_arrow);
        return arrows;
    }

    void draw_unloaded_terrain() const {
        if (flat() && simulation_.following())
            return;
        for (const auto &body : simulation_.unloaded_terrain())
            draw_scene_body(runtime_, body, false, flat(), body_color(body, false));
    }

    void draw_bodies(Bodies which, BodyParts parts) const {
        const bool moving = which == Bodies::moving;
        for (std::size_t id = 0; id < drawn_.size(); ++id) {
            const auto handle = drawn_[id];
            const auto &simulated = world().body(handle);
            if ((simulated.motion != Motion::fixed) != moving || !in_view(simulated))
                continue;
            const Body body = presented(handle, simulated);
            if (parts.solids)
                draw_scene_body(runtime_, body, handle == player_, flat(), color_of(id, body));
            if (parts.marks)
                draw_marks(id, body);
        }
    }

    void draw_marks(std::size_t id, const Body &body) const {
        const auto on_top = runtime_.raised(top(drawn_[id]));
        if (layers_.shows(Layer::collision_shapes))
            draw_collision_shape(runtime_, body);
        if (id < routes_.size() && !routes_[id].empty())
            draw_polyline(runtime_,
                          kinetra::polyline_within(body.position, routes_[id],
                                                   inner_radius(body) - kinetra_lab::route_line_pixels / 2 /
                                                                            runtime_.camera.pixels_per_unit),
                          route_color(drawn_[id]));
    }

    Color color_of(std::size_t id, const Body &body) const {
        if (id < groups_.size() && groups_[id])
            return group_color(simulation_.rules(), *groups_[id]);
        return body_color(body, drawn_[id] == player_);
    }

    void draw_doors(bool open) const {
        for (const auto &door : simulation_.rules().doors())
            if (door.open == open) {
                const auto on_top = runtime_.raised(open ? 0 : height_of(door.body, false));
                draw_door(runtime_, door);
            }
    }

    void draw_entrance_rings() const {
        for (const auto &ring : rings_) {
            draw_ring(runtime_, ring.at, EntranceRing::radius, 1, ring_width / 2, rule_color::track);
            draw_ring(runtime_, ring.at, EntranceRing::radius, ring.left, ring_width, ring.color);
        }
    }

    void draw_entrance_numbers() const {
        for (const auto &ring : rings_) {
            const Vec3 at = at_height(ring.at, 0);
            const auto pixel = eye_.screen(at);
            if (!pixel)
                continue;
            const auto text = std::to_string(ring.agents);
            const float scale =
                eye_.pixels_per_unit(at) * EntranceRing::radius * ring_text_share / font::cap_height;
            const Vec2 size{drawn_text_width(runtime_, text) * scale, font::cap_height * scale};
            draw_text(runtime_, text, *pixel - size / 2, scale, ring.color, {.outline = rule_color::outline});
        }
    }

    void draw_under_bodies() const {
        draw_doors(true);
        draw_entrance_rings();
        for (std::size_t id = 0; id < routes_.size(); ++id)
            if (!routes_[id].empty())
                draw_route(runtime_, position(drawn_[id]), routes_[id], route_color(drawn_[id]));
        const float aid_width = runtime_.camera.world_length(aid_line_pixels);
        for (std::size_t id = 0; layers_.shows(Layer::aids) && id < drawn_.size(); ++id) {
            const auto handle = drawn_[id];
            if (layers_.shows(Layer::trail))
                if (const auto *trail = application_.trail(handle))
                    kinetra::draw_debug_trail(runtime_, *trail, layer_color::trail, aid_line_pixels,
                                              std::identity{});
            const auto *aids = aided(handle);
            if (!aids)
                continue;
            if (layers_.shows(Layer::sensing)) {
                for (const float range : {aids->range, aids->terrain_range})
                    if (range > 0)
                        draw_debug_box(runtime_, aids->position, {range, range}, 0, layer_color::sensing);
                for (const auto &sensed : aids->sensed)
                    draw_debug_circle(runtime_, sensed.center, sensed.radius, layer_color::sensing);
            }
            if (layers_.shows(Layer::encounter) && aids->encounter)
                runtime_.renderer().line(position(handle), aids->encounter->neighbor, aid_width,
                                         layer_color::encounter);
        }
    }

    void draw_arrows() const {
        for (const auto handle : drawn_) {
            const auto &simulated = world().body(handle);
            if (simulated.motion == Motion::fixed || !in_view(simulated))
                continue;
            const auto on_top = runtime_.raised(top(handle));
            if (layers_.shows(Layer::velocity))
                kinetra::draw_debug_arrow(runtime_, position(handle), velocity_arrow_of(simulated.velocity),
                                          arrow_reference, layer_color::vectors, kinetra::velocity_arrow);
            for (const auto &force : forces_of(handle))
                kinetra::draw_debug_arrow(runtime_, position(handle), force.vector, arrow_reference,
                                          force.color, *force.style);
            if (const auto *aids = layers_.shows(Layer::wanted) ? aided(handle) : nullptr)
                kinetra::draw_debug_arrow(runtime_, position(handle), velocity_arrow_of(aids->wanted),
                                          arrow_reference, layer_color::wanted, kinetra::velocity_arrow);
        }
    }

    void draw_encounters() const {
        for (std::size_t id = 0; layers_.shows(Layer::encounter) && id < drawn_.size(); ++id)
            if (const auto *aids = aided(drawn_[id]); aids && aids->encounter) {
                const auto &encounter = *aids->encounter;
                Body agent = world().body(drawn_[id]);
                agent.position = encounter.agent;
                {
                    const auto scene = runtime_.scene(eye_.view());
                    draw_outline(runtime_, agent, layer_color::encounter);
                    draw_outline(runtime_, encounter.other, layer_color::encounter);
                }
                const Vec3 met = at_height(encounter.agent, 0);
                const float radius = eye_.pixels_per_unit(met) * bounding_radius(agent);
                kinetra::draw_debug_label(runtime_, eye_, met,
                                          kinetra::inspector_number(encounter.time, 2) + " S",
                                          layer_color::encounter, {radius + 3, -radius - 9});
            }
    }

    void draw_ranges() const {
        if (layers_.shows(Layer::home_range)) {
            const float width = runtime_.camera.world_length(1);
            for (const auto &agent : simulation_.population().agents()) {
                if (!agent.active())
                    continue;
                runtime_.renderer().line(position(agent.body()), agent.home(), width,
                                         layer_color::home_range);
                runtime_.renderer().circle(agent.home(), 3 * width, layer_color::home_range);
                if (simulation_.selection().home() &&
                    length(agent.home() - *simulation_.selection().home()) < 0.001f)
                    draw_debug_circle(runtime_, agent.home(), application_.tuning().wander.range,
                                      layer_color::home_range);
            }
        }
        if (const auto &showcase = simulation_.showcase().showcase();
            showcase && layers_.shows(Layer::showcase))
            draw_showcase(runtime_, application_, *showcase);
    }

    void draw_over_bodies() const {
        draw_doors(false);
        if (simulation_.selection().home())
            for (const auto &agent : simulation_.population().agents())
                if (length(agent.home() - *simulation_.selection().home()) < 0.001f) {
                    const auto on_top = runtime_.raised(top(agent.body()));
                    draw_debug_circle(runtime_, position(agent.body()), 0.8f, {1, 1, 0});
                    if (layers_.shows(Layer::velocity) || layers_.shows(Layer::forces) ||
                        layers_.shows(Layer::wanted))
                        draw_debug_circle(runtime_, position(agent.body()), arrow_reference,
                                          limit_ring_color);
                }
        if (layers_.shows(Layer::active_agents))
            for (const auto &agent : simulation_.population().agents())
                if (agent.active()) {
                    const auto on_top = runtime_.raised(top(agent.body()));
                    runtime_.renderer().circle(position(agent.body()), 0.18f, layer_color::active_agents);
                }
        if (overlays_.particles)
            kinetra::draw_particles(runtime_.renderer(), *overlays_.particles);
        for (const auto &ring : overlays_.rings)
            kinetra::draw_pulse_ring(runtime_, ring.at, action_ring_radius, ring.pulse, ring.color);
    }

    Runtime &runtime_;
    const Application &application_;
    const Simulation &simulation_{application_.simulation()};
    const Layers &layers_;
    const FrameOverlays &overlays_;
    const SceneCamera eye_;
    const BodyHandle player_{simulation_.bodies().player()};
    std::vector<BodyHandle> drawn_;
    std::vector<std::optional<std::size_t>> groups_;
    std::vector<EntranceRing> rings_;
    std::vector<std::span<const Vec2>> routes_;
};
}

Color group_color(const RuleRunner &rules, std::size_t rule) {
    constexpr auto colors = ui::default_theme().colors.categories;
    const auto groups =
        std::ranges::count_if(rules.rules().first(rule), [](const RulePlan &before) { return !before.open; });
    return colors[std::size_t(groups) % colors.size()];
}

std::vector<EntranceRing> entrance_rings(const Simulation &simulation) {
    constexpr double ticks_per_second = 1 / double(float(tick_seconds));
    const auto &rules = simulation.rules();
    std::vector<EntranceRing> rings;
    for (std::size_t rule = 0; rule < rules.rules().size(); ++rule) {
        const auto next = rules.next_group(rule, ticks_per_second);
        if (!next || next->seconds > EntranceRing::seconds)
            continue;
        const auto &area = rules.rules()[rule].enter.area;
        rings.push_back({.at = (area.min + area.max) / 2,
                         .left = float(next->seconds / EntranceRing::seconds),
                         .agents = next->agents,
                         .color = group_color(rules, rule)});
    }
    std::ranges::stable_sort(rings, {}, &EntranceRing::left);
    std::vector<EntranceRing> clear;
    for (const auto &ring : rings)
        if (std::ranges::none_of(clear, [&](const EntranceRing &sooner) {
                return distance(sooner.at, ring.at) < 2 * EntranceRing::radius;
            }))
            clear.push_back(ring);
    return clear;
}

void render(Runtime &runtime, const Application &application, const Layers &layers,
            const FrameOverlays &overlays, SceneView view) {
    const kinetra::ScopedCameraShift follow_drawn_body(runtime.camera, drawn_camera_shift(application));
    runtime.begin();
    {
        std::optional<kinetra::ScopedShake> shaken;
        if (overlays.shake)
            shaken.emplace(runtime, *overlays.shake);
        WorldDrawing(runtime, application, layers, overlays, view).draw();
    }

    if (overlays.statistics) {
        const auto &theme = runtime.theme();
        const auto rows = statistics_rows(application, overlays, theme);
        const auto place = statistics_place(theme, runtime.camera.viewport, rows, overlays.controls);
        ui::draw_status_strip(runtime, theme, rows, place.strip, place.scale);
    }
    if (overlays.controls)
        overlays.controls->draw(runtime, runtime.theme());
    if (overlays.menu)
        overlays.menu->draw(runtime, overlays.entries);
    if (overlays.menu)
        kinetra::draw_inspector(runtime, *overlays.menu, overlays.inspector, overlays.inspection,
                                overlays.frame_times, kinetra_lab::statistics_space);
    else if (overlays.frame_times)
        draw_frame_times(runtime, *overlays.frame_times);
    if (overlays.settings)
        overlays.settings->draw(runtime);
    if (overlays.on_top)
        overlays.on_top(runtime.camera);
    runtime.end();
}

ui::TouchControls<Action> touch_controls() {
    return ui::TouchControls<Action>{
        {ui::move_stick<Action>(), ui::action_button(Action::turn_right, ">", ui::TouchCorner::bottom_right),
         ui::action_button(Action::turn_left, "<", ui::TouchCorner::bottom_right)}};
}

std::vector<ui::StatusRow> statistics_rows(const Application &application, const FrameOverlays &overlays,
                                           const ui::Theme &theme) {
    const auto &simulation = application.simulation();
    const auto &agents = simulation.population().agents();
    const auto active =
        std::count_if(agents.begin(), agents.end(), [](const auto &agent) { return agent.active(); });
    const auto &time = application.time();
    std::vector<ui::StatusRow> rows{
        {{"FPS", std::to_string(int(overlays.fps))},
         kinetra_lab::ups_item(overlays.ups, time.rate(double(overlays.target_ups))),
         {"Agents", std::to_string(active) + " / " + std::to_string(agents.size())},
         simulation.scenario() == Scenario::terrain
             ? ui::StatusItem{"Chunks", std::to_string(simulation.streamer().terrain().chunks().size())}
             : ui::StatusItem{"Scene", kinetra_lab::sentence_case(simulation.name())}},
        {kinetra_lab::running_item(theme, !application.paused())}};
    if (time.speed() != 1)
        rows.back().push_back({"Speed", std::string(time.speed_label())});
    rows.back().push_back(simulation.reciprocal_avoidance()
                              ? ui::StatusItem{"Avoid limit", std::to_string(simulation.avoidance_limited())}
                              : ui::StatusItem{"Avoidance", "Legacy"});
    return rows;
}

StatisticsPlace statistics_place(const ui::Theme &theme, Vec2 viewport,
                                 const std::vector<ui::StatusRow> &rows,
                                 const ui::TouchControls<Action> *controls) {
    const auto span = controls ? controls->free_span(viewport) : ui::FreeSpan{0, viewport.x};
    const float room = std::max(0.f, span.width() - 2 * hud::margin);
    float widest = 0;
    for (const auto &row :
         ui::status_strip_layout(theme, rows, {}, std::numeric_limits<float>::max(), 1).rows)
        for (const auto &item : row)
            widest = std::max(widest, item.item.size.x);
    const float scale = std::min(hud::text_scale, room / (widest + 2 * theme.metrics.padding));
    return {ui::status_strip_layout(theme, rows, {span.left + hud::margin, viewport.y - hud::margin}, room,
                                    scale),
            scale};
}

Vec2 drawn_camera_shift(const Application &application) {
    const auto &simulation = application.simulation();
    const auto player = simulation.bodies().player();
    const auto followed = application.camera_target() ? application.camera_target()
                          : simulation.scenario() == Scenario::terrain && simulation.following()
                              ? std::optional(player)
                              : std::nullopt;
    return followed ? application.presented_pose(*followed).position -
                          simulation.bodies().world().body(*followed).position
                    : Vec2{};
}

void explain_screen(kinetra::ui::Frame &frame, const Application &application, const FrameOverlays &overlays,
                    const kinetra::Camera2D &camera) {
    const auto &simulation = application.simulation();
    const auto &world = simulation.bodies().world();
    const auto player = simulation.bodies().player();
    std::vector<bool> agent(simulation.bodies().moving_count());
    for (const auto &each : simulation.population().agents())
        agent[simulation.bodies().mover_index(each.body())] = true;
    const auto drawn = drawing_order(simulation);
    const auto groups = groups_of(simulation);
    const auto explain_rules = [&] {
        for (const auto &door : simulation.rules().doors())
            kinetra::ui::explain(frame, kinetra::convex_shape(door.body), {0, height_of(door.body, false)},
                                 "demo.object.door");
        for (const auto &ring : entrance_rings(simulation))
            frame.explain_world(std::array{ring.at}, EntranceRing::radius, "demo.object.entrance");
    };
    for (const bool moving : {false, true}) {
        for (std::size_t id = 0; id < drawn.size(); ++id) {
            const auto handle = drawn[id];
            const auto &simulated = world.body(handle);
            if ((simulated.motion != Motion::fixed) != moving ||
                !simulation.view().overlaps(bounds(simulated)))
                continue;
            Body body = simulated;
            if (moving) {
                const auto pose = application.presented_pose(handle);
                body.position = pose.position;
                body.angle = pose.angle;
            }
            const std::string_view card = !moving            ? "demo.object.obstacle"
                                          : handle == player ? "demo.object.player"
                                          : groups[id]       ? "demo.object.group"
                                          : agent[id]        ? "demo.object.agent"
                                                             : "demo.object.prop";
            kinetra::ui::explain(frame, kinetra::convex_shape(body), {0, height_of(body, handle == player)},
                                 card);
        }
        if (!moving)
            explain_rules();
    }
    const auto viewport = camera.viewport;
    if (overlays.statistics)
        frame.explain(statistics_place(frame.theme(), viewport,
                                       statistics_rows(application, overlays, frame.theme()),
                                       overlays.controls)
                          .strip.panel,
                      "demo.hud.statistics");
    if (overlays.controls)
        overlays.controls->explain(frame, std::array<std::string_view, 3>{"demo.hud.move_stick",
                                                                          "demo.hud.turn_right",
                                                                          "demo.hud.turn_left"});
    if (overlays.menu) {
        overlays.menu->explain(frame, viewport, overlays.entries, "demo.menu.panel");
        kinetra::explain_inspector(
            frame, *overlays.menu, viewport, overlays.inspector, overlays.inspection,
            overlays.frame_times != nullptr, kinetra_lab::statistics_space,
            {.panel = "demo.inspector.panel", .close = "demo.inspector.close", .lock = "demo.inspector.lock"},
            "demo.hud.frame_times");
    }
    if (overlays.settings)
        overlays.settings->explain(frame, viewport,
                                   kinetra::SettingsCards{.panel = "demo.settings.panel",
                                                          .settings_button = "demo.settings.settings_button",
                                                          .debug_button = "demo.settings.debug_button",
                                                          .gif_button = "demo.settings.gif_button",
                                                          .leave = "demo.settings.scenarios",
                                                          .resume = "demo.settings.resume",
                                                          .exit = "demo.settings.exit"});
}

namespace {
std::string speed_text(const Application &application) {
    const auto &time = application.time();
    return time.speed() == 1 ? std::string() : " " + std::string(time.speed_label());
}
std::string systems_off_text(const Application &application) {
    const auto off = application.systems_off();
    return off.empty() ? std::string() : " | " + kinetra::systems_off_line(off);
}
}

std::string status_text(const Application &application, const Layers &layers) {
    const auto &simulation = application.simulation();
    const bool streamed = simulation.scenario() == Scenario::terrain;
    const auto layout = streamed ? std::to_string(simulation.streamer().terrain().chunks().size()) + " chunks"
                                 : simulation.name();
    const auto camera =
        simulation.following() ? (streamed ? "camera FOLLOW" : "camera FIXED") : "camera FREE";
    return std::to_string(simulation.population().agents().size()) + " agents | " +
           (application.paused() ? "PAUSED" : "running") + speed_text(application) + " | " + layout + " | " +
           camera + " | paths " + (layers.shows(Layer::paths) ? "ON" : "OFF") +
           (simulation.reciprocal_avoidance() ? " | avoidance RECIPROCAL | " : " | avoidance LEGACY | ") +
           std::string(action_text(application.last_action())) + systems_off_text(application);
}

}
