#include "demo/presentation/renderer.h"
#include "demo/world/showcase.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/body_view.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/inspector.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace demo {
using namespace kinetra;
namespace {

/// The bodies render() draws in one pass: the fixed terrain, or whatever moves.
enum class Bodies { fixed, moving };

/// The ring around the selected agent that shows where an arrow at its limit ends.
constexpr Color limit_ring_color{1, 1, 1, 0.35f};

/// Width of a trail and of the line to an encounter's neighbor, in screen pixels.
constexpr float aid_line_pixels = 2;

/// The player's route; agents' routes have the PATHS layer color.
constexpr Color player_route_color{0.6f, 1, 0.3f};

void draw_polyline(Runtime &runtime, std::span<const Vec2> points, Color color) {
    if (!points.empty())
        kinetra_lab::draw_route(runtime, points.front(), points.subspan(1), color, std::identity{});
}

/// A closed loop through `points`, `width` world units wide: back and forth for two points.
void draw_loop(Runtime &runtime, std::span<const Vec2> points, float width, Color color) {
    for (std::size_t i = 0; i + 1 < points.size(); ++i)
        runtime.renderer().line(points[i], points[i + 1], width, color);
    if (points.size() > 2)
        runtime.renderer().line(points.back(), points.front(), width, color);
}

/// The SHOWCASE layer: what the script steers by. A shuttle: each agent's stops in the order
/// it visits them, with a dot at each and a ring at the one it heads for or holds at. A follow
/// script: each lure's loop with the lure on it, and each agent's slot where it is now, tied
/// to the agent as drawn, so the formation shows and how loosely it is held.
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

/// The outline of `body`: a circle, a polygon or a box, at a two-pixel width.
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

/// Draws `body` in the color of its motion, the player's own, with its heading over a body
/// that moves.
void draw_scene_body(Runtime &runtime, const Body &body, bool is_player) {
    Color color = body.motion == Motion::fixed        ? motion_color::fixed
                  : body.motion == Motion::controlled ? motion_color::controlled
                                                      : motion_color::dynamic;
    if (is_player)
        color = motion_color::player;
    draw_body(runtime, body, color);
    if (body.motion != Motion::fixed)
        draw_heading(runtime, body, 0.05f, {0.03f, 0.08f, 0.1f});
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

/// The statistics line of `overlays` for `application`.
std::string statistics_text(const Application &application, const FrameOverlays &overlays) {
    const auto &simulation = application.simulation();
    const auto active =
        std::count_if(simulation.population().agents().begin(), simulation.population().agents().end(),
                      [](const auto &agent) { return agent.active(); });
    const auto layout = simulation.scenario() == Scenario::terrain
                            ? "CHUNKS " + std::to_string(simulation.streamer().terrain().chunks().size())
                            : std::string(scenario_label(simulation.scenario()));
    auto text =
        "FPS " + std::to_string(int(overlays.fps)) + " AGENTS " + std::to_string(active) + "/" +
        std::to_string(simulation.population().agents().size()) + " " + layout +
        (simulation.reciprocal_avoidance() ? " AVOID LIMIT " + std::to_string(simulation.avoidance_limited())
                                           : " AVOID LEGACY");
    // What the time controls and the UPS row did to time is not visible in the simulation itself.
    if (application.paused())
        text += " PAUSED";
    if (application.time().speed() != 1)
        text += " SLOW " + std::string(application.time().speed_label());
    if (!application.paused() && overlays.target_ups != real_time_ups)
        text +=
            " UPS " + std::to_string(std::llround(overlays.ups)) + "/" + std::to_string(overlays.target_ups);
    return text;
}

/// The bodies in the order they are drawn: the movers in mover order, then the terrain in
/// loaded order. Not the world's order, which removals shuffle, so that bodies that overlap on
/// screen stack the same way whatever streaming did.
std::vector<BodyHandle> drawing_order(const Simulation &simulation) {
    std::vector<BodyHandle> drawn(simulation.bodies().movers().begin(), simulation.bodies().movers().end());
    drawn.insert(drawn.end(), simulation.streamer().handles().begin(), simulation.streamer().handles().end());
    return drawn;
}

} // namespace

void render(Runtime &runtime, const Application &application, const Layers &layers,
            const FrameOverlays &overlays) {
    const auto &simulation = application.simulation();
    const auto &world = simulation.bodies().world();
    const auto player = simulation.bodies().player();
    const auto drawn = drawing_order(simulation);
    // A moving body as drawn: its interpolated pose; fixed terrain never moves.
    const auto presented = [&](BodyHandle handle, const Body &body) {
        if (body.motion == Motion::fixed)
            return body;
        Body shown = body;
        const auto pose = application.presented_pose(handle);
        shown.position = pose.position;
        shown.angle = pose.angle;
        return shown;
    };
    const auto position = [&](BodyHandle handle) { return application.presented_pose(handle).position; };
    // The camera follows the drawn player, or the drawn agent it is locked on, not the
    // simulated one, or that body would jitter on screen. Only for this frame's drawing: the
    // session keeps its camera.
    const bool streamed = simulation.scenario() == Scenario::terrain;
    const kinetra::ScopedCameraShift follow_drawn_body(runtime.camera, drawn_camera_shift(application));
    runtime.begin();
    // Distant Ghost terrain is sampled for presentation only; it owns no physics or agents.
    if (streamed && !simulation.following()) {
        const auto center = world.body(player).position;
        const auto half = runtime.camera.viewport * (1.25f / 10.f);
        const Aabb resident{center - half, center + half};
        if (simulation.view().min.x < resident.min.x || simulation.view().min.y < resident.min.y ||
            simulation.view().max.x > resident.max.x || simulation.view().max.y > resident.max.y) {
            // The preview's chunks are in world coordinates; the view in the simulation's.
            for (const auto &[coordinate, bodies] : simulation.streamer().preview().chunks())
                for (const auto &chunk_body : bodies) {
                    const auto body = simulation.streamer().local(chunk_body);
                    if (simulation.view().overlaps(bounds(body)) && !resident.overlaps(bounds(body)))
                        draw_scene_body(runtime, body, false);
                }
        }
    }
    // Each route the PATHS layer shows, by the mover index of the body that follows it, which
    // is its index in `drawn`.
    std::vector<std::span<const Vec2>> routes;
    if (layers.shows(Layer::paths)) {
        routes.resize(simulation.bodies().moving_count());
        routes[simulation.bodies().mover_index(player)] = simulation.walker().route();
        for (const auto &agent : simulation.population().agents())
            if (agent.active())
                routes[simulation.bodies().mover_index(agent.body())] = agent.route();
    }
    const auto route_color = [&](BodyHandle body) {
        return body == player ? player_route_color : layer_color::paths;
    };
    const auto &motion = application.tuning().motion;
    // A body's velocity as its share of MAX SPEED.
    const auto velocity_arrow_of = [&](Vec2 velocity) {
        return kinetra::arrow_vector(velocity, motion.max_speed, arrow_reference);
    };
    // One arrow of FORCES: a force as its share of ACCELERATION, its color and its style.
    struct ForceArrow {
        Vec2 vector;
        Color color;
        const kinetra::ArrowStyle *style;
    };
    // The parts of FORCES that are on, for body `body`; none for a body that was not steered
    // in the last tick. RESULT comes first and is the widest, so the parts are drawn inside it
    // and a part that decides the result alone shows in its own color with a white edge.
    const auto forces_of = [&](BodyHandle body) {
        std::vector<ForceArrow> arrows;
        const auto *forces = layers.shows(Layer::forces) ? simulation.record().forces(body) : nullptr;
        if (!forces)
            return arrows;
        const auto add = [&](Vec2 force, Color color, const kinetra::ArrowStyle &style) {
            arrows.push_back(
                {kinetra::arrow_vector(force, motion.max_acceleration, arrow_reference), color, &style});
        };
        if (layers.shows(Layer::result))
            add(forces->acceleration, layer_color::result_force, kinetra::result_arrow);
        if (layers.shows(Layer::seek))
            add(forces->seek, layer_color::seek_force, kinetra::force_arrow);
        if (layers.shows(Layer::avoidance))
            add(forces->avoidance, layer_color::avoidance_force, kinetra::force_arrow);
        if (layers.shows(Layer::separation) && !simulation.reciprocal_avoidance())
            add(forces->separation, layer_color::separation_force, kinetra::force_arrow);
        return arrows;
    };
    // The bodies whose motion aids show: what the simulation recorded in the last tick, or for a
    // trail what the application kept.
    const auto aided = [&](BodyHandle body) {
        return layers.shows(Layer::aids) ? simulation.record().aids(body) : nullptr;
    };
    const auto wanted_arrow_of = [&](const MotionAids &aids) { return velocity_arrow_of(aids.wanted); };
    const auto draw_bodies = [&](Bodies which) {
        const bool moving = which == Bodies::moving;
        for (std::size_t id = 0; id < drawn.size(); ++id) {
            const auto handle = drawn[id];
            const auto &simulated = world.body(handle);
            if ((simulated.motion != Motion::fixed) != moving ||
                !simulation.view().overlaps(bounds(simulated)))
                continue;
            const Body body = presented(handle, simulated);
            draw_scene_body(runtime, body, handle == player);
            if (layers.shows(Layer::collision_shapes))
                draw_collision_shape(runtime, body);
            // The start of the body's own route, over this body only, up to its inner radius so
            // it never reaches a neighbor: the bodies drawn after it cover it again where they
            // overlap.
            if (id < routes.size() && !routes[id].empty())
                draw_polyline(
                    runtime,
                    kinetra::polyline_within(body.position, routes[id],
                                             inner_radius(body) - kinetra_lab::route_line_pixels / 2 /
                                                                      runtime.camera.pixels_per_unit),
                    route_color(handle));
        }
    };
    // Terrain first, then every route, then whatever moves, so no route hides a player or an
    // agent: a route is long, and a piece of it under a body is no loss. The velocity vectors
    // and the steering forces follow over the bodies: they are short, and one that ends under a
    // neighbor would not say how it ends.
    draw_bodies(Bodies::fixed);
    for (std::size_t id = 0; id < routes.size(); ++id)
        if (!routes[id].empty())
            draw_route(runtime, position(drawn[id]), routes[id], route_color(drawn[id]));
    // The aids under the bodies: what steering sensed, where the body was and the line to the
    // neighbor it answers.
    const float aid_width = runtime.camera.world_length(aid_line_pixels);
    for (std::size_t id = 0; layers.shows(Layer::aids) && id < drawn.size(); ++id) {
        const auto handle = drawn[id];
        if (layers.shows(Layer::trail))
            if (const auto *trail = application.trail(handle))
                kinetra::draw_debug_trail(runtime, *trail, layer_color::trail, aid_line_pixels,
                                          std::identity{});
        const auto *aids = aided(handle);
        if (!aids)
            continue;
        if (layers.shows(Layer::sensing)) {
            for (const float range : {aids->range, aids->terrain_range})
                if (range > 0)
                    draw_debug_box(runtime, aids->position, {range, range}, 0, layer_color::sensing);
            for (const auto &sensed : aids->sensed)
                draw_debug_circle(runtime, sensed.center, sensed.radius, layer_color::sensing);
        }
        if (layers.shows(Layer::encounter) && aids->encounter)
            runtime.renderer().line(position(handle), aids->encounter->neighbor, aid_width,
                                    layer_color::encounter);
    }
    draw_bodies(Bodies::moving);
    // Over the bodies: each moving body's velocity, the parts of its steering and the velocity
    // its steering wants.
    for (const auto handle : drawn) {
        const auto &simulated = world.body(handle);
        if (simulated.motion == Motion::fixed || !simulation.view().overlaps(bounds(simulated)))
            continue;
        if (layers.shows(Layer::velocity))
            kinetra::draw_debug_arrow(runtime, position(handle), velocity_arrow_of(simulated.velocity),
                                      arrow_reference, layer_color::vectors, kinetra::velocity_arrow);
        for (const auto &force : forces_of(handle))
            kinetra::draw_debug_arrow(runtime, position(handle), force.vector, arrow_reference, force.color,
                                      *force.style);
        if (const auto *aids = layers.shows(Layer::wanted) ? aided(handle) : nullptr)
            kinetra::draw_debug_arrow(runtime, position(handle), wanted_arrow_of(*aids), arrow_reference,
                                      layer_color::wanted, kinetra::velocity_arrow);
    }
    // Over the bodies: where the body and its neighbor are predicted to touch, and when.
    for (std::size_t id = 0; layers.shows(Layer::encounter) && id < drawn.size(); ++id)
        if (const auto *aids = aided(drawn[id]); aids && aids->encounter) {
            const auto &encounter = *aids->encounter;
            Body agent = world.body(drawn[id]);
            agent.position = encounter.agent;
            draw_outline(runtime, agent, layer_color::encounter);
            draw_outline(runtime, encounter.other, layer_color::encounter);
            // Beside the agent's outline, above and to the right of it, clear of the neighbor's.
            const float radius = runtime.camera.pixels_per_unit * bounding_radius(agent);
            kinetra::draw_debug_label(runtime, encounter.agent,
                                      kinetra::inspector_number(encounter.time, 2) + " S",
                                      layer_color::encounter, {radius + 3, -radius - 9});
        }
    if (layers.shows(Layer::home_range)) {
        // Every awake agent is tied to its home; the range itself would clutter the view for
        // a whole crowd, so only the selected agent shows it.
        const float width = runtime.camera.world_length(1);
        for (const auto &agent : simulation.population().agents()) {
            if (!agent.active())
                continue;
            runtime.renderer().line(position(agent.body()), agent.home(), width, layer_color::home_range);
            runtime.renderer().circle(agent.home(), 3 * width, layer_color::home_range);
            if (simulation.selection().home() &&
                length(agent.home() - *simulation.selection().home()) < 0.001f)
                draw_debug_circle(runtime, agent.home(), application.tuning().wander.range,
                                  layer_color::home_range);
        }
    }
    if (const auto &showcase = simulation.showcase().showcase(); showcase && layers.shows(Layer::showcase))
        draw_showcase(runtime, application, *showcase);
    if (simulation.selection().home())
        for (const auto &agent : simulation.population().agents())
            if (length(agent.home() - *simulation.selection().home()) < 0.001f) {
                draw_debug_circle(runtime, position(agent.body()), 0.8f, {1, 1, 0});
                // Where an arrow of the selected agent ends at its limit, while one shows.
                if (layers.shows(Layer::velocity) || layers.shows(Layer::forces) ||
                    layers.shows(Layer::wanted))
                    draw_debug_circle(runtime, position(agent.body()), arrow_reference, limit_ring_color);
            }
    if (layers.shows(Layer::active_agents))
        for (const auto &agent : simulation.population().agents())
            if (agent.active())
                runtime.renderer().circle(position(agent.body()), 0.18f, layer_color::active_agents);

    if (overlays.statistics) {
        const auto text = statistics_text(application, overlays);
        const auto place = statistics_place(runtime.camera.viewport, text, overlays.controls);
        runtime.renderer().box(runtime.camera.screen_to_world(place.band.center()),
                               place.band.size / 2 / runtime.camera.pixels_per_unit, 0,
                               {0.025f, 0.035f, 0.06f});
        draw_text(runtime, text, place.origin, place.scale, hud::statistics_color);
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

StatisticsPlace statistics_place(Vec2 viewport, std::string_view text,
                                 const ui::TouchControls<Action> *controls) {
    const float width = kinetra::text_width(text);
    if (!controls || !controls->shown())
        return {{{0, viewport.y - 28}, {std::min(viewport.x, 2 * hud::margin + width * hud::text_scale), 26}},
                {hud::margin, hud::line_top(viewport, 1)},
                hud::text_scale};
    // Between the inner edges of the left corner's controls and the right corner's.
    float left = 0, right = viewport.x;
    for (const auto &state : controls->states())
        if (state.center.x < viewport.x / 2)
            left = std::max(left, state.center.x + state.radius);
        else
            right = std::min(right, state.center.x - state.radius);
    const float room = std::max(0.f, right - left);
    const float scale =
        width > 0 ? std::clamp((room - 2 * hud::margin) / width, 0.f, hud::text_scale) : hud::text_scale;
    const float band_width = std::min(room, 2 * hud::margin + width * scale);
    const ui::Rect band{{(left + right - band_width) / 2, viewport.y - 28}, {band_width, 26}};
    // The glyphs are 7 pixels high at scale 1, centered in the band.
    return {band, {band.corner.x + hud::margin, band.center().y - 3.5f * scale}, scale};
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
    // As render() draws them: the terrain, then whatever moves, so a mover lies on top.
    for (const bool moving : {false, true})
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
                                          : agent[id]        ? "demo.object.agent"
                                                             : "demo.object.prop";
            kinetra::ui::explain(frame, kinetra::convex_shape(body), card);
        }
    const auto viewport = camera.viewport;
    if (overlays.statistics)
        frame.explain(
            statistics_place(viewport, statistics_text(application, overlays), overlays.controls).band,
            "demo.hud.statistics");
    // The touch controls, over the statistics and under the menu, as render() draws them: the
    // move stick, then the turn buttons (touch_controls()).
    if (overlays.controls && overlays.controls->shown()) {
        constexpr std::array control_cards{"demo.hud.move_stick", "demo.hud.turn_right",
                                           "demo.hud.turn_left"};
        const auto states = overlays.controls->states();
        for (std::size_t i = 0; i < states.size() && i < control_cards.size(); ++i)
            frame.explain({states[i].center - Vec2{states[i].radius, states[i].radius},
                           Vec2{2 * states[i].radius, 2 * states[i].radius}},
                          control_cards[i]);
    }
    if (overlays.menu) {
        overlays.menu->explain(frame, viewport, overlays.entries, "demo.menu.panel");
        // Where draw_inspector() puts the inspector and the frame-time graph.
        const float scale = kinetra::inspector_graph_scale(*overlays.menu, viewport);
        auto graph = kinetra::FrameTimeGraph::origin(viewport);
        graph.x += kinetra::FrameTimeGraph::width * (1 - scale);
        if (overlays.inspector && overlays.inspection) {
            const auto area = kinetra::inspector_area(
                *overlays.menu, viewport, overlays.frame_times != nullptr, kinetra_lab::statistics_space);
            const auto box = overlays.inspector->bounds(*overlays.inspection, area);
            if (box.min.x < box.max.x) {
                overlays.inspector->explain(frame, *overlays.inspection, area,
                                            {.panel = "demo.inspector.panel",
                                             .close = "demo.inspector.close",
                                             .lock = "demo.inspector.lock"});
                graph.y = box.max.y + 12;
            }
        }
        if (overlays.frame_times && scale > 0)
            frame.explain(
                {graph - Vec2{4, 4} * scale,
                 Vec2{kinetra::FrameTimeGraph::width + 8, kinetra::FrameTimeGraph::total_height} * scale},
                "demo.hud.frame_times");
    }
    if (overlays.settings)
        overlays.settings->explain(frame, viewport,
                                   kinetra_lab::with_time_cards({.panel = "demo.settings.panel",
                                                                 .settings_button = "demo.settings.settings_button",
                                                                 .debug_button = "demo.settings.debug_button",
                                                                 .leave = "demo.settings.scenarios",
                                                                 .resume = "demo.settings.resume",
                                                                 .exit = "demo.settings.exit"},
                                                                "demo"));
}

namespace {
/// The speed part of the summary, with its separator: empty at the base rate, else the
/// factor, such as ` 1/4x`.
std::string speed_text(const Application &application) {
    const auto &time = application.time();
    return time.speed() == 1 ? std::string() : " " + std::string(time.speed_label());
}
/// The `systems off` part of the summary, with its separator; empty while every system runs.
std::string systems_off_text(const Application &application) {
    const auto off = application.systems_off();
    return off.empty() ? std::string() : " | " + kinetra_lab::systems_off_line(off);
}
} // namespace

std::string status_text(const Application &application, const Layers &layers) {
    const auto &simulation = application.simulation();
    const bool streamed = simulation.scenario() == Scenario::terrain;
    const auto layout = streamed ? std::to_string(simulation.streamer().terrain().chunks().size()) + " chunks"
                                 : std::string(scenario_label(simulation.scenario()));
    const auto camera =
        simulation.following() ? (streamed ? "camera FOLLOW" : "camera FIXED") : "camera FREE";
    return std::to_string(simulation.population().agents().size()) + " agents | " +
           (application.paused() ? "PAUSED" : "running") + speed_text(application) + " | " + layout + " | " + camera + " | paths " +
           (layers.shows(Layer::paths) ? "ON" : "OFF") +
           (simulation.reciprocal_avoidance() ? " | avoidance RECIPROCAL | " : " | avoidance LEGACY | ") +
           std::string(action_text(application.last_action())) + systems_off_text(application);
}

} // namespace demo
