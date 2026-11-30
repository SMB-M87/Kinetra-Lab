#include "demo/presentation/renderer.h"
#include "kinetra_lab/route.h"
#include "kinetra_lab/session.h"
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/inspector.h>

#include <algorithm>
#include <cmath>
#include <limits>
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

void draw_route(Runtime &runtime, Vec2 start, std::span<const Vec2> route, Color color) {
    kinetra_lab::draw_route(runtime, start, route, color, std::identity{});
    if (!route.empty())
        runtime.circle(route.back(), 0.2f, color);
}

/// Radius of the largest circle around the body's position that stays inside the body, so the
/// start of its route never reaches a neighbor.
float inner_radius(const Body &body) {
    if (body.shape == Shape::circle)
        return body.radius;
    if (body.shape == Shape::polygon) {
        // Distance to the nearest edge, assuming the position lies inside the polygon.
        float nearest = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i < body.vertices.size(); ++i)
            nearest = std::min(nearest, distance_to_segment({}, body.vertices[i],
                                                            body.vertices[(i + 1) % body.vertices.size()]));
        return body.vertices.empty() ? 0.f : nearest;
    }
    return std::min(body.half_extents.x, body.half_extents.y);
}

void draw_collision_shape(Runtime &runtime, const Body &body) {
    if (body.shape == Shape::circle)
        draw_debug_circle(runtime, body.position, body.radius, layer_color::collisions);
    else if (body.shape == Shape::polygon) {
        for (std::size_t i = 0; i < body.vertices.size(); ++i)
            runtime.line(body.position + rotated(body.vertices[i], body.angle),
                         body.position + rotated(body.vertices[(i + 1) % body.vertices.size()], body.angle),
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
            runtime.line(body.position + rotated(body.vertices[i], body.angle),
                         body.position + rotated(body.vertices[(i + 1) % body.vertices.size()], body.angle),
                         runtime.camera.world_length(2), color);
    else
        draw_debug_box(runtime, body.position, body.half_extents, body.angle, color);
}

void draw_body(Runtime &runtime, const Body &body, bool is_player) {
    Color color = body.motion == Motion::fixed        ? Color{0.3f, 0.36f, 0.45f}
                  : body.motion == Motion::controlled ? Color{0.18f, 0.75f, 0.82f}
                                                      : Color{0.95f, 0.53f, 0.2f};
    if (is_player)
        color = {0.55f, 1.f, 0.35f};
    if (body.shape == Shape::circle)
        runtime.circle(body.position, body.radius, color);
    else if (body.shape == Shape::polygon) {
        std::vector<Vec2> vertices;
        for (auto vertex : body.vertices)
            vertices.push_back(body.position + rotated(vertex, body.angle));
        runtime.polygon(vertices, color);
    } else
        runtime.box(body.position, body.half_extents, body.angle, color);
    if (body.motion != Motion::fixed) {
        const float size = local_extents(body).x;
        runtime.line(body.position, body.position + rotated({size, 0}, body.angle), 0.05f,
                     {0.03f, 0.08f, 0.1f});
    }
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

} // namespace

void render(Runtime &runtime, const Application &application, const DebugLayers &layers,
            const FrameOverlays &overlays) {
    const auto &scene = application.scene();
    const auto &options = application.presentation();
    // A moving body as drawn: its interpolated pose; fixed terrain never moves.
    const auto presented = [&](std::size_t id, const Body &body) {
        if (body.motion == Motion::fixed)
            return body;
        Body shown = body;
        const auto pose = application.presented_pose(id);
        shown.position = pose.position;
        shown.angle = pose.angle;
        return shown;
    };
    const auto position = [&](std::size_t id) { return application.presented_pose(id).position; };
    // The camera follows the drawn player, or the drawn agent it is locked on, not the
    // simulated one, or that body would jitter on screen. Only for this frame's drawing: the
    // session keeps its camera.
    const bool streamed = scene.scenario() == Scenario::terrain;
    const auto followed = application.camera_target()     ? application.camera_target()
                          : streamed && scene.following() ? std::optional(scene.player())
                                                          : std::nullopt;
    const kinetra::ScopedCameraShift follow_drawn_body(
        runtime.camera, followed ? position(*followed) - scene.world().body(*followed).position : Vec2{});
    runtime.begin();
    // Distant Ghost terrain is sampled for presentation only; it owns no physics or agents.
    if (streamed && !scene.following()) {
        const auto center = scene.world().body(scene.player()).position;
        const auto half = runtime.camera.viewport * (1.25f / 10.f);
        const Aabb resident{center - half, center + half};
        if (scene.view().min.x < resident.min.x || scene.view().min.y < resident.min.y ||
            scene.view().max.x > resident.max.x || scene.view().max.y > resident.max.y) {
            for (const auto &[coordinate, bodies] : scene.preview().chunks())
                for (const auto &body : bodies)
                    if (scene.view().overlaps(bounds(body)) && !resident.overlaps(bounds(body)))
                        draw_body(runtime, body, false);
        }
    }
    // Each route the PATHS layer shows, by the id of the body that follows it.
    std::vector<std::span<const Vec2>> routes;
    if (options.paths) {
        routes.resize(scene.world().bodies().size());
        routes[scene.player()] = scene.player_path();
        for (const auto &agent : scene.agents())
            if (agent.active())
                routes[agent.body_id()] = agent.route();
    }
    const auto route_color = [&](std::size_t body) {
        return body == scene.player() ? player_route_color : layer_color::paths;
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
    // The parts of FORCES that are on, for body `id`; none for a body that was not steered in
    // the last tick. RESULT comes first and is the widest, so the parts are drawn inside it
    // and a part that decides the result alone shows in its own color with a white edge.
    const auto forces_of = [&](std::size_t id) {
        std::vector<ForceArrow> arrows;
        const auto *forces = options.forces ? scene.forces(id) : nullptr;
        if (!forces)
            return arrows;
        const auto add = [&](Vec2 force, Color color, const kinetra::ArrowStyle &style) {
            arrows.push_back(
                {kinetra::arrow_vector(force, motion.max_acceleration, arrow_reference), color, &style});
        };
        if (layers.result_force)
            add(forces->acceleration, layer_color::result_force, kinetra::result_arrow);
        if (layers.seek_force)
            add(forces->seek, layer_color::seek_force, kinetra::force_arrow);
        if (layers.avoidance_force)
            add(forces->avoidance, layer_color::avoidance_force, kinetra::force_arrow);
        if (layers.separation_force && !scene.reciprocal_avoidance())
            add(forces->separation, layer_color::separation_force, kinetra::force_arrow);
        return arrows;
    };
    // The bodies whose motion aids show: what the scene recorded in the last tick, or for a
    // trail what the application kept.
    const auto aided = [&](std::size_t id) { return layers.aids ? scene.aids(id) : nullptr; };
    const auto wanted_arrow_of = [&](const MotionAids &aids) { return velocity_arrow_of(aids.wanted); };
    const auto draw_bodies = [&](Bodies which) {
        const bool moving = which == Bodies::moving;
        for (std::size_t id = 0; id < scene.world().bodies().size(); ++id) {
            const auto &simulated = scene.world().body(id);
            if ((simulated.motion != Motion::fixed) != moving || !scene.view().overlaps(bounds(simulated)))
                continue;
            const Body body = presented(id, simulated);
            draw_body(runtime, body, id == scene.player());
            if (layers.collisions)
                draw_collision_shape(runtime, body);
            // The start of the body's own velocity vector and route, over this body only: the
            // bodies drawn after it cover them again where they overlap.
            if (moving && options.vectors)
                kinetra::draw_debug_arrow_within(runtime, body.position, velocity_arrow_of(body.velocity),
                                                 arrow_reference, inner_radius(body), layer_color::vectors,
                                                 kinetra::velocity_arrow);
            if (moving)
                for (const auto &force : forces_of(id))
                    kinetra::draw_debug_arrow_within(runtime, body.position, force.vector, arrow_reference,
                                                     inner_radius(body), force.color, *force.style);
            if (const auto *aids = moving && layers.wanted ? aided(id) : nullptr)
                kinetra::draw_debug_arrow_within(runtime, body.position, wanted_arrow_of(*aids),
                                                 arrow_reference, inner_radius(body), layer_color::wanted,
                                                 kinetra::velocity_arrow);
            if (id < routes.size() && !routes[id].empty())
                draw_polyline(
                    runtime,
                    kinetra::polyline_within(body.position, routes[id],
                                             inner_radius(body) - kinetra_lab::route_line_pixels / 2 /
                                                                      runtime.camera.pixels_per_unit),
                    route_color(id));
        }
    };
    // Terrain first, then the velocity vectors, the steering forces and every route, then
    // whatever moves, so none of them hides a player or an agent while they still cross the
    // terrain they pass.
    draw_bodies(Bodies::fixed);
    if (options.vectors)
        for (std::size_t id = 0; id < scene.world().bodies().size(); ++id) {
            const auto &simulated = scene.world().body(id);
            if (simulated.motion == Motion::fixed || !scene.view().overlaps(bounds(simulated)))
                continue;
            kinetra::draw_debug_arrow(runtime, position(id), velocity_arrow_of(simulated.velocity),
                                      arrow_reference, layer_color::vectors, kinetra::velocity_arrow);
        }
    if (options.forces)
        for (std::size_t id = 0; id < scene.world().bodies().size(); ++id) {
            const auto &simulated = scene.world().body(id);
            if (simulated.motion == Motion::fixed || !scene.view().overlaps(bounds(simulated)))
                continue;
            for (const auto &force : forces_of(id))
                kinetra::draw_debug_arrow(runtime, position(id), force.vector, arrow_reference, force.color,
                                          *force.style);
        }
    for (std::size_t body = 0; body < routes.size(); ++body)
        if (!routes[body].empty())
            draw_route(runtime, position(body), routes[body], route_color(body));
    // The aids under the bodies: what steering sensed, where the body was, the line to the
    // neighbor it answers and the velocity it wants.
    const float aid_width = runtime.camera.world_length(aid_line_pixels);
    for (std::size_t id = 0; layers.aids && id < scene.world().bodies().size(); ++id) {
        if (layers.trail)
            if (const auto *trail = application.trail(id))
                kinetra::draw_debug_trail(runtime, *trail, layer_color::trail, aid_line_pixels,
                                          std::identity{});
        const auto *aids = aided(id);
        if (!aids)
            continue;
        if (layers.sensing) {
            for (const float range : {aids->range, aids->terrain_range})
                if (range > 0)
                    draw_debug_box(runtime, aids->position, {range, range}, 0, layer_color::sensing);
            for (const auto &sensed : aids->sensed)
                draw_debug_circle(runtime, sensed.center, sensed.radius, layer_color::sensing);
        }
        if (layers.encounter && aids->encounter)
            runtime.line(position(id), aids->encounter->neighbor, aid_width, layer_color::encounter);
        if (layers.wanted)
            kinetra::draw_debug_arrow(runtime, position(id), wanted_arrow_of(*aids), arrow_reference,
                                      layer_color::wanted, kinetra::velocity_arrow);
    }
    draw_bodies(Bodies::moving);
    // Over the bodies: where the body and its neighbor are predicted to touch, and when.
    for (std::size_t id = 0; layers.aids && layers.encounter && id < scene.world().bodies().size(); ++id)
        if (const auto *aids = aided(id); aids && aids->encounter) {
            const auto &encounter = *aids->encounter;
            Body agent = scene.world().body(id);
            agent.position = encounter.agent;
            draw_outline(runtime, agent, layer_color::encounter);
            draw_outline(runtime, encounter.other, layer_color::encounter);
            // Beside the agent's outline, above and to the right of it, clear of the neighbor's.
            const float radius = runtime.camera.pixels_per_unit * bounding_radius(agent);
            kinetra::draw_debug_label(runtime, encounter.agent,
                                      kinetra::inspector_number(encounter.time, 2) + " S",
                                      layer_color::encounter, {radius + 3, -radius - 9});
        }
    if (layers.home_range) {
        // Every awake agent is tied to its home; the range itself would clutter the view for
        // a whole crowd, so only the selected agent shows it.
        const float width = runtime.camera.world_length(1);
        for (const auto &agent : scene.agents()) {
            if (!agent.active())
                continue;
            runtime.line(position(agent.body_id()), agent.home(), width, layer_color::home_range);
            runtime.circle(agent.home(), 3 * width, layer_color::home_range);
            if (scene.selected_agent() && length(agent.home() - *scene.selected_agent()) < 0.001f)
                draw_debug_circle(runtime, agent.home(), application.tuning().wander.range,
                                  layer_color::home_range);
        }
    }
    if (scene.selected_agent())
        for (const auto &agent : scene.agents())
            if (length(agent.home() - *scene.selected_agent()) < 0.001f) {
                draw_debug_circle(runtime, position(agent.body_id()), 0.8f, {1, 1, 0});
                // Where an arrow of the selected agent ends at its limit, while one shows.
                if (options.vectors || options.forces || (layers.aids && layers.wanted))
                    draw_debug_circle(runtime, position(agent.body_id()), arrow_reference, limit_ring_color);
            }
    if (layers.active_agents)
        for (const auto &agent : scene.agents())
            if (agent.active())
                runtime.circle(position(agent.body_id()), 0.18f, layer_color::active_agents);

    if (overlays.statistics) {
        const auto active = std::count_if(scene.agents().begin(), scene.agents().end(),
                                          [](const auto &agent) { return agent.active(); });
        const auto layout = streamed ? "CHUNKS " + std::to_string(scene.terrain().chunks().size())
                                     : std::string(scenario_label(scene.scenario()));
        auto text =
            "FPS " + std::to_string(int(overlays.fps)) + " AGENTS " + std::to_string(active) + "/" +
            std::to_string(scene.agents().size()) + " " + layout +
            (scene.reciprocal_avoidance() ? " AVOID LIMIT " + std::to_string(scene.avoidance_limited())
                                          : " AVOID LEGACY");
        // What the debug menu's SIMULATION rows did to time is not visible in the scene itself.
        if (application.paused())
            text += " PAUSED";
        else if (overlays.target_ups != real_time_ups)
            text += " UPS " + std::to_string(std::llround(overlays.ups)) + "/" +
                    std::to_string(overlays.target_ups);
        const float width =
            std::min(runtime.camera.viewport.x, 2 * hud::margin + float(text.size()) * 6 * hud::text_scale);
        runtime.box(runtime.camera.screen_to_world({width / 2, runtime.camera.viewport.y - 15}),
                    Vec2{width / 2, 13} / runtime.camera.pixels_per_unit, 0, {0.025f, 0.035f, 0.06f});
        hud::draw_line(runtime, text, 1, hud::statistics_color);
    }
    if (overlays.menu)
        overlays.menu->draw(runtime, overlays.entries);
    if (overlays.menu)
        kinetra::draw_inspector(runtime, *overlays.menu, overlays.inspector, overlays.inspection,
                                overlays.frame_times, kinetra_lab::statistics_space);
    else if (overlays.frame_times)
        draw_frame_times(runtime, *overlays.frame_times);
    if (overlays.settings)
        overlays.settings->draw(runtime);
    runtime.end();
}

std::string status_text(const Application &application) {
    const auto &scene = application.scene();
    const bool streamed = scene.scenario() == Scenario::terrain;
    const auto layout = streamed ? std::to_string(scene.terrain().chunks().size()) + " chunks"
                                 : std::string(scenario_label(scene.scenario()));
    const auto camera = scene.following() ? (streamed ? "camera FOLLOW" : "camera FIXED") : "camera FREE";
    return std::to_string(scene.agents().size()) + " agents | " +
           (application.paused() ? "PAUSED" : "running") + " | " + layout + " | " + camera + " | paths " +
           (application.presentation().paths ? "ON" : "OFF") +
           (scene.reciprocal_avoidance() ? " | avoidance RECIPROCAL | " : " | avoidance LEGACY | ") +
           std::string(action_text(application.last_action()));
}

} // namespace demo
