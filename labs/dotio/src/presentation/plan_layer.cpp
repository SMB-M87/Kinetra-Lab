#include "dotio/presentation/plan_layer.h"

#include "dotio/ai/pursuit_search.h"
#include "dotio/application.h"
#include "dotio/debug/layers.h"
#include "dotio/navigation/grid.h"
#include "dotio/picking.h"
#include "dotio/simulation.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/debug_arrow.h>

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace dotio {
namespace {
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;

constexpr Color backing{0.025f, 0.035f, 0.06f};
constexpr float backing_pixels = 4, way_pixels = 6, player_way_pixels = 4, later_pixels = 2.5f;
constexpr float dash_pixels = 9, later_dash_pixels = 5;
constexpr float ring_pixels = 4, ring_gap_pixels = 5;
constexpr float goal_pixels = 16, goal_rim_pixels = 3, round_text_scale = 2;
constexpr float full_size_cell_pixels = 60;
constexpr kinetra::ArrowStyle head{.width = 1, .head = 15, .head_angle = 0.5f, .filled_head = true};
constexpr Vec2 beside{0.7f, -0.7f};
constexpr std::array<Vec2, 4> lanes{{{-9, 5}, {9, -5}, {5, 11}, {-5, -11}}};

Color color_of(const PlanTrack &track) {
    return track.player ? layer_color::plan_player : layer_color::plan;
}

PlanTrack track_from(Vec2 body, float radius, float height, bool player,
                     const std::vector<PursuitStep> &steps, std::size_t goal_round) {
    PlanTrack track{.body = body,
                    .radius = radius,
                    .height = height,
                    .player = player,
                    .stops = {},
                    .goal = 0,
                    .holds_until = 0};
    const auto here = std::ranges::find_if(
        steps, [&](const PursuitStep &step) { return Grid::cell_of(step.at) == Grid::cell_of(body); });
    for (auto step = here == steps.end() ? steps.begin() : here; step != steps.end(); ++step) {
        if (!track.stops.empty() && track.stops.back().at == step->at)
            track.stops.back().last_round = step->round;
        else
            track.stops.push_back({step->at, step->round, step->round});
    }
    for (std::size_t i = 0; i < track.stops.size(); ++i)
        if (track.stops[i].first_round <= goal_round)
            track.goal = i;
    if (!track.stops.empty()) {
        auto &goal = track.stops[track.goal];
        goal.last_round = std::min(goal.last_round, std::max(goal.first_round, goal_round));
    }
    return track;
}

bool share_a_stop(const PlanTrack &a, const PlanTrack &b) {
    for (std::size_t i = 1; i < a.stops.size(); ++i)
        for (std::size_t j = 1; j < b.stops.size(); ++j)
            if (a.stops[i].at == b.stops[j].at)
                return true;
    return false;
}

std::vector<Vec2> drawn_points(const Runtime &runtime, std::span<const PlanTrack> tracks, std::size_t index) {
    const auto &track = tracks[index];
    Vec2 lane;
    for (std::size_t other = 0; other < tracks.size() && !track.player; ++other)
        if (other != index && share_a_stop(tracks[other], track))
            lane = lanes[index % lanes.size()] * runtime.camera.world_length(1);
    std::vector<Vec2> points{to_world(track.body)};
    for (std::size_t i = 1; i < track.stops.size(); ++i)
        points.push_back(to_world(track.stops[i].at) + lane);
    return points;
}

void dashed_line(Runtime &runtime, Vec2 from, Vec2 to, float width, float dash, Color color) {
    const float length = kinetra::length(to - from);
    const Vec2 along = kinetra::normalized(to - from);
    for (float at = 0; at < length; at += 2 * dash)
        runtime.renderer().line(from + along * at, from + along * std::min(at + dash, length), width, color);
}

std::string rounds_of(const PlanStop &stop) {
    return stop.first_round == stop.last_round
               ? std::to_string(stop.first_round)
               : std::to_string(stop.first_round) + "-" + std::to_string(stop.last_round);
}

void centered_text(Runtime &runtime, Vec2 pixel, const std::string &text, float scale, Color fill,
                   Color ink) {
    const Vec2 half = Vec2{kinetra::drawn_text_width(runtime, text), 7} * (scale / 2);
    runtime.renderer().box(runtime.camera.screen_to_world(pixel),
                           (half + Vec2{2, 2} * scale) / runtime.camera.pixels_per_unit, 0, fill);
    kinetra::draw_text(runtime, text, kinetra::overlay::snapped(pixel - half), scale, ink);
}

void goal_disc(Runtime &runtime, Vec2 pixel, const std::string &text, float size, Color color) {
    const Vec2 center = runtime.camera.screen_to_world(pixel);
    const float world = size * runtime.camera.world_length(1);
    runtime.renderer().circle(center, (goal_pixels + goal_rim_pixels) * world, backing);
    runtime.renderer().circle(center, goal_pixels * world, color);
    centered_text(runtime, pixel, text, round_text_scale * size, color, backing);
}
}

std::vector<PlanTrack> plan_tracks(Simulation &world) {
    std::vector<PlanTrack> tracks;
    const auto plan = world.expected_pursuit();
    if (!plan)
        return tracks;
    for (const auto &pursuer : plan->pursuers) {
        const auto &enemy = world.get_enemies()[pursuer.slot];
        if (!enemy.is_active || enemy.generation() != pursuer.generation)
            continue;
        auto &track =
            tracks.emplace_back(track_from(enemy.body.position, enemy.body.radius, standing_height(enemy),
                                           false, pursuer.steps, plan->goal_round));
        if (track.goal == 0 && enemy.pursuit_goal &&
            Grid::cell_of(*enemy.pursuit_goal) == Grid::cell_of(enemy.body.position))
            track.holds_until = plan->goal_round;
    }
    if (tracks.empty())
        return tracks;
    const auto &player = world.get_player().body;
    tracks.push_back(track_from(player.position, player.radius, solid_height::player, true, plan->player,
                                plan->goal_round));
    return tracks;
}

void draw_plan_lines(Runtime &runtime, std::span<const PlanTrack> tracks) {
    const float pixel = runtime.camera.world_length(1);
    for (const bool under : {true, false})
        for (std::size_t index = 0; index < tracks.size(); ++index) {
            const auto &track = tracks[index];
            const auto points = drawn_points(runtime, tracks, index);
            const Color color = under ? backing : color_of(track);
            for (std::size_t i = 1; i < points.size(); ++i) {
                const bool later = i > track.goal;
                const float width = (later          ? later_pixels
                                     : track.player ? player_way_pixels
                                                    : way_pixels) +
                                    (under ? backing_pixels : 0);
                if (later || track.player)
                    dashed_line(runtime, points[i - 1], points[i], width * pixel,
                                (later ? later_dash_pixels : dash_pixels) * pixel, color);
                else
                    runtime.renderer().line(points[i - 1], points[i], width * pixel, color);
            }
            if (under || points.size() <= track.goal + 1)
                continue;
            const Vec2 from = points[points.size() - 2];
            if (const auto arrow = kinetra::debug_arrow(from, points.back() - from, pixel,
                                                        runtime.camera.pixels_per_unit, head))
                runtime.renderer().polygon(std::array{arrow->tip, arrow->left, arrow->right}, color);
        }
}

void draw_plan_rings(Runtime &runtime, std::span<const PlanTrack> tracks) {
    const float pixel = runtime.camera.world_length(1);
    for (const auto &track : tracks) {
        if (track.player)
            continue;
        const auto on_top = runtime.raised(track.height);
        const float radius = world_length(track.radius) + ring_gap_pixels * pixel;
        runtime.renderer().ellipse_outline(to_world(track.body), {radius, radius}, 0, ring_pixels * pixel,
                                           color_of(track));
    }
}

void draw_plan_rounds(Runtime &runtime, const kinetra::SceneCamera &eye, std::span<const PlanTrack> tracks) {
    const float size =
        world_length(Grid::cell_size) * runtime.camera.pixels_per_unit < full_size_cell_pixels ? 0.5f : 1;
    for (const bool goals : {false, true})
        for (std::size_t index = 0; index < tracks.size(); ++index) {
            const auto &track = tracks[index];
            const auto points = drawn_points(runtime, tracks, index);
            for (std::size_t i = 1; i <= track.goal; ++i) {
                const auto at = eye.screen(kinetra::at_height(points[i], 0));
                if ((i == track.goal) != goals || !at)
                    continue;
                const auto text = rounds_of(track.stops[i]);
                const Color color = color_of(track);
                if (!goals) {
                    centered_text(runtime, *at, text, round_text_scale * size, backing, color);
                    continue;
                }
                goal_disc(runtime, *at, text, size, color);
            }
        }
    for (const auto &track : tracks) {
        const auto top = kinetra::at_height(to_world(track.body), track.height);
        const auto at = eye.screen(top);
        if (track.holds_until == 0 || !at)
            continue;
        const float away = world_length(track.radius) * eye.pixels_per_unit(top) + ring_gap_pixels +
                           ring_pixels + goal_pixels * size;
        goal_disc(runtime, *at + beside * away, std::to_string(track.holds_until), size, color_of(track));
    }
}
}
