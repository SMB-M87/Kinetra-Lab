#include "plan_sketch.h"

#include "dotio/application.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/renderer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dotio {
namespace {
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;

constexpr Color backing{0.025f, 0.035f, 0.06f};

struct Stop {
    Vec2 at;
    std::size_t first{}, last{};
};

struct Track {
    Vec2 start;
    std::vector<Stop> stops;
    std::size_t goal{};
    float body{};
    Color color;
    std::string name;
    bool player{};
};

std::string rounds(const Stop &stop) {
    return stop.first == stop.last ? std::to_string(stop.first)
                                   : std::to_string(stop.first) + "-" + std::to_string(stop.last);
}

std::vector<Stop> stops_of(const std::vector<SketchPoint> &points, Vec2 body) {
    std::size_t from = 0;
    for (std::size_t i = 0; i < points.size(); ++i)
        if (Grid::cell_of(points[i].at) == Grid::cell_of(body)) {
            from = i;
            break;
        }
    std::vector<Stop> stops;
    for (std::size_t i = from; i < points.size(); ++i) {
        if (!stops.empty() && stops.back().at == points[i].at)
            stops.back().last = points[i].round;
        else
            stops.push_back({points[i].at, points[i].round, points[i].round});
    }
    return stops;
}

std::vector<Track> tracks(Application &application) {
    std::vector<Track> result;
    auto &world = application.simulation();
    const auto &group = world.pursuit_group();
    if (!group)
        return result;
    const auto goal_round = std::min(std::max<std::size_t>(group->depth, 1), goal_rounds);
    const auto add = [&](const std::vector<SketchPoint> &points, const kinetra::Vec2 at, float radius,
                         Color color, std::string name, bool player) {
        Track track{.start = at,
                    .stops = stops_of(points, at),
                    .goal = 0,
                    .body = radius,
                    .color = color,
                    .name = std::move(name),
                    .player = player};
        for (std::size_t i = 0; i < track.stops.size(); ++i)
            if (track.stops[i].first <= goal_round)
                track.goal = i;
        result.push_back(std::move(track));
    };
    char letter = 'A';
    for (const auto &hunter : group->hunters) {
        const auto &enemy = world.get_enemies()[hunter.slot];
        add(hunter.points, enemy.body.position, enemy.body.radius, layer_color::plan,
            std::string(1, letter++), false);
    }
    const auto &player = world.get_player();
    add(group->prey, player.body.position, player.body.radius, layer_color::plan_player, "YOU", true);
    return result;
}

void dashed(Runtime &runtime, Vec2 from, Vec2 to, float width, Color color, float dash_pixels) {
    const float dash = runtime.camera.world_length(dash_pixels), length = kinetra::length(to - from);
    if (length <= 0)
        return;
    const auto along = (to - from) / length;
    for (float at = 0; at < length; at += 2 * dash)
        runtime.renderer().line(from + along * at, from + along * std::min(at + dash, length), width, color);
}

void ring(Runtime &runtime, Vec2 center, float radius, float pixels, Color color) {
    runtime.renderer().ellipse_outline(center, {radius, radius}, 0, runtime.camera.world_length(pixels),
                                       color);
}

void tag(Runtime &runtime, Vec2 screen_center, const std::string &text, Color fill, Color ink,
         float scale = 1) {
    const float width = kinetra::drawn_text_width(runtime, text) * scale, height = 7 * scale;
    runtime.renderer().box(runtime.camera.screen_to_world(screen_center),
                           Vec2{width / 2 + 4, height / 2 + 4} / runtime.camera.pixels_per_unit, 0, fill);
    kinetra::draw_text(runtime, text, kinetra::overlay::snapped(screen_center - Vec2{width / 2, height / 2}),
                       scale, ink);
}

void arrow_head(Runtime &runtime, Vec2 from, Vec2 tip, float pixels, Color color) {
    const float length = kinetra::length(tip - from);
    if (length <= 0)
        return;
    const auto along = (tip - from) / length;
    const float size = runtime.camera.world_length(pixels);
    const Vec2 side{-along.y, along.x};
    const std::array head{tip, tip - along * size + side * (size * 0.55f),
                          tip - along * size - side * (size * 0.55f)};
    runtime.renderer().polygon(head, color);
}

std::vector<Vec2> line_points(const Track &track, Vec2 lane, float world_per_pixel) {
    std::vector<Vec2> points{to_world(track.start)};
    for (std::size_t i = 1; i < track.stops.size(); ++i)
        points.push_back(to_world(track.stops[i].at) + lane * world_per_pixel);
    return points;
}

Vec2 lane_of(const std::vector<Track> &all, std::size_t index) {
    constexpr std::array<Vec2, 5> lanes{{{-9, 5}, {9, -5}, {5, 11}, {-5, -11}, {0, 0}}};
    for (std::size_t other = 0; other < all.size(); ++other)
        for (std::size_t i = 1; other != index && i < all[other].stops.size(); ++i)
            for (std::size_t j = 1; j < all[index].stops.size(); ++j)
                if (all[other].stops[i].at == all[index].stops[j].at)
                    return lanes[all[index].player ? 4 : index % 4];
    return {};
}

void lines_under(Runtime &runtime, const std::vector<Track> &all) {
    const float pixel = runtime.camera.world_length(1);
    for (const bool back : {true, false})
        for (std::size_t t = 0; t < all.size(); ++t) {
            const auto points = line_points(all[t], lane_of(all, t), pixel);
            const auto color = back ? backing : all[t].color;
            for (std::size_t i = 1; i < points.size(); ++i) {
                const bool later = i > all[t].goal;
                const float width = (later ? 2.5f : all[t].player ? 4.f : 6.f) + (back ? 4.f : 0.f);
                if (later || all[t].player)
                    dashed(runtime, points[i - 1], points[i], width * pixel, color, later ? 5 : 9);
                else
                    runtime.renderer().line(points[i - 1], points[i], width * pixel, color);
            }
        }
}

void lines_over(Runtime &runtime, const std::vector<Track> &all) {
    const float pixel = runtime.camera.world_length(1);
    for (std::size_t t = 0; t < all.size(); ++t) {
        const auto &track = all[t];
        const auto points = line_points(track, lane_of(all, t), pixel);
        if (!track.player)
            ring(runtime, points.front(), world_length(track.body) + 5 * pixel, 4, track.color);
        if (points.size() > track.goal + 1)
            arrow_head(runtime, points[points.size() - 2], points.back(), 13, track.color);
    }
    for (const bool goals : {false, true})
        for (std::size_t t = 0; t < all.size(); ++t) {
            const auto &track = all[t];
            const auto points = line_points(track, lane_of(all, t), pixel);
            for (std::size_t i = 1; i <= track.goal; ++i) {
                if ((i == track.goal) != goals)
                    continue;
                const auto at = runtime.camera.world_to_screen(points[i]);
                if (goals) {
                    runtime.renderer().circle(points[i], 19 * pixel, backing);
                    runtime.renderer().circle(points[i], 16 * pixel, track.color);
                    tag(runtime, at, rounds(track.stops[i]), track.color, backing, 2);
                } else {
                    tag(runtime, at, rounds(track.stops[i]), backing, track.color, 2);
                }
            }
        }
}

void cells_under(Runtime &runtime, const std::vector<Track> &all) {
    const float half = world_length(Grid::cell_size) / 2, pixel = runtime.camera.world_length(1);
    for (const auto &track : all)
        for (std::size_t i = 1; i < track.stops.size(); ++i) {
            auto fill = track.color;
            const bool goal = i == track.goal && !track.player;
            fill.a = goal ? 0.42f : 0.2f;
            const auto center = to_world(track.stops[i].at);
            const float inset = half - 2 * pixel;
            runtime.renderer().box(center, {inset, inset}, 0, fill);
        }
    for (const auto &track : all) {
        if (track.player || track.goal == 0)
            continue;
        const auto center = to_world(track.stops[track.goal].at);
        const float inset = half - 4 * pixel;
        for (const auto &[a, b] : {std::pair{Vec2{-1, -1}, Vec2{1, -1}}, std::pair{Vec2{1, -1}, Vec2{1, 1}},
                                   std::pair{Vec2{1, 1}, Vec2{-1, 1}}, std::pair{Vec2{-1, 1}, Vec2{-1, -1}}})
            runtime.renderer().line(center + a * inset, center + b * inset, 4 * pixel, track.color);
    }
}

void cells_over(Runtime &runtime, const std::vector<Track> &all) {
    const float pixel = runtime.camera.world_length(1);
    std::map<std::pair<int, int>, int> used;
    for (const auto &track : all) {
        const auto body = to_world(track.start);
        if (!track.player) {
            ring(runtime, body, world_length(track.body) + 5 * pixel, 3, track.color);
            tag(runtime,
                runtime.camera.world_to_screen(body) +
                    Vec2{world_length(track.body) * runtime.camera.pixels_per_unit + 18, 0},
                track.name, track.color, backing, 2);
        }
        for (std::size_t i = 1; i < track.stops.size(); ++i) {
            const auto cell = Grid::cell_of(track.stops[i].at);
            const int nth = used[{cell.row, cell.column}]++;
            const auto text = track.name + rounds(track.stops[i]);
            const float width = 2 * kinetra::drawn_text_width(runtime, text);
            const auto corner = runtime.camera.world_to_screen(to_world(track.stops[i].at)) + Vec2{-41, 35};
            tag(runtime, corner + Vec2{width / 2, -float(nth) * 25}, text, track.color, backing, 2);
        }
    }
}

std::vector<Vec2> around(std::vector<Vec2> points) {
    std::sort(points.begin(), points.end(),
              [](Vec2 a, Vec2 b) { return std::pair(a.x, a.y) < std::pair(b.x, b.y); });
    points.erase(std::unique(points.begin(), points.end()), points.end());
    if (points.size() < 3)
        return points;
    const auto turn = [](Vec2 o, Vec2 a, Vec2 b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };
    std::vector<Vec2> hull(2 * points.size());
    std::size_t k = 0;
    for (const auto point : points) {
        while (k >= 2 && turn(hull[k - 2], hull[k - 1], point) <= 0)
            --k;
        hull[k++] = point;
    }
    for (std::size_t i = points.size() - 1, low = k + 1; i-- > 0;) {
        while (k >= low && turn(hull[k - 2], hull[k - 1], points[i]) <= 0)
            --k;
        hull[k++] = points[i];
    }
    hull.resize(k - 1);
    return hull;
}

void net_under(Runtime &runtime, const std::vector<Track> &all) {
    const float pixel = runtime.camera.world_length(1);
    std::vector<Vec2> goals;
    for (const auto &track : all)
        if (!track.player)
            goals.push_back(to_world(track.goal == 0 ? track.start : track.stops[track.goal].at));
    const auto hull = around(goals);
    auto fill = layer_color::plan;
    fill.a = 0.28f;
    if (hull.size() >= 3)
        runtime.renderer().polygon(hull, fill);
    for (std::size_t i = 0; i < hull.size(); ++i)
        runtime.renderer().line(hull[i], hull[(i + 1) % hull.size()], 2 * pixel, layer_color::plan);
}

void net_over(Runtime &runtime, const std::vector<Track> &all) {
    const float pixel = runtime.camera.world_length(1);
    for (const auto &track : all) {
        const auto body = to_world(track.start);
        const float radius = world_length(track.body);
        if (!track.player)
            ring(runtime, body, radius + 5 * pixel, 3, track.color);
        const auto end = to_world(track.stops[track.goal].at);
        const float length = kinetra::length(end - body);
        if (track.goal == 0 || length < radius)
            continue;
        const auto along = (end - body) / length;
        const auto from = body + along * (radius + 6 * pixel), to = end - along * (radius + 4 * pixel);
        if (length > 2 * radius) {
            runtime.renderer().line(from, to - along * (10 * pixel), 8 * pixel, backing);
            dashed(runtime, from, to - along * (10 * pixel), 4 * pixel, track.color, 7);
            arrow_head(runtime, from, to, 14, track.color);
        }
        auto ghost = track.color;
        ghost.a = 0.45f;
        runtime.renderer().circle(end, radius, ghost);
        ring(runtime, end, radius, 2.5f, track.color);
        tag(runtime,
            runtime.camera.world_to_screen(end) +
                (track.player ? Vec2{0, -radius * runtime.camera.pixels_per_unit - 16} : Vec2{}),
            track.player ? "YOU" : rounds(track.stops[track.goal]), track.player ? backing : track.color,
            track.player ? track.color : backing, 2);
    }
}
}

void draw_plan_sketch_under(Runtime &runtime, Application &application) {
    const auto all = tracks(application);
    if (all.empty())
        return;
    if (application.plan_sketch == 1)
        lines_under(runtime, all);
    else if (application.plan_sketch == 2)
        cells_under(runtime, all);
    else
        net_under(runtime, all);
}

void draw_plan_sketch_over(Runtime &runtime, Application &application) {
    const auto all = tracks(application);
    if (all.empty())
        return;
    if (application.plan_sketch == 1)
        lines_over(runtime, all);
    else if (application.plan_sketch == 2)
        cells_over(runtime, all);
    else
        net_over(runtime, all);
}
}
