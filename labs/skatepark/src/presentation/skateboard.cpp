#include "skatepark/presentation/skateboard.h"

#include "skatepark/look.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/solid3.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Pose;
using kinetra::Vec2;
using kinetra::Vec3;
using Outline = std::vector<Vec3>;

constexpr float half_length = 0.40f, half_width = 0.105f, flat_half = 0.255f, kick = 2.9f, hollow = 0.007f;
constexpr float deck_bottom = 0.052f, underside_top = 0.0025f, plies_top = 0.0095f, grip_top = 0.0115f;
constexpr float narrowest = 0.12f;
constexpr int cap_rows = 9, straight_rows = 14, across = 10;

constexpr float truck_reach = 0.225f, wheel_reach = 0.1f, wheel_radius = 0.027f;
constexpr float shadow_lift = 0.008f, shadow_reach = 6;
constexpr float shadow_half_length = 0.33f, shadow_half_width = 0.12f;

float part_of(int step, int steps) {
    return static_cast<float>(step) / static_cast<float>(steps);
}

Vec2 around(float share) {
    return kinetra::unit_vector(4 * kinetra::asin(1) * share);
}

struct Row {
    float x, half;
};

std::vector<Row> deck_rows() {
    std::vector<Row> rows;
    const float straight = half_length - half_width;
    constexpr float quarter = 0.25f;
    for (int step = 0; step < cap_rows; ++step) {
        const Vec2 round = around(quarter * part_of(step, cap_rows));
        rows.push_back({-straight - half_width * round.x, half_width * std::max(narrowest, round.y)});
    }
    for (int step = 0; step <= straight_rows; ++step)
        rows.push_back({straight * (2 * part_of(step, straight_rows) - 1), half_width});
    for (int step = cap_rows - 1; step >= 0; --step) {
        const Vec2 round = around(quarter * part_of(step, cap_rows));
        rows.push_back({straight + half_width * round.x, half_width * std::max(narrowest, round.y)});
    }
    return rows;
}

float rise(float x) {
    const float past = std::max(0.f, std::abs(x) - flat_half);
    return kick * past * past;
}

kinetra::SurfaceMesh deck_layer(float bottom, float top) {
    std::vector<Outline> outlines;
    for (const auto &row : deck_rows()) {
        auto &outline = outlines.emplace_back();
        const auto at = [&](int step, float height) {
            const float y = row.half * (2 * part_of(step, across) - 1), share = y / half_width;
            outline.push_back({row.x, y, deck_bottom + rise(row.x) + height + hollow * share * share});
        };
        for (int step = 0; step <= across; ++step)
            at(step, bottom);
        for (int step = across; step >= 0; --step)
            at(step, top);
    }
    return kinetra::loft_mesh(outlines);
}

struct Ring {
    float along, radius;
};

kinetra::SurfaceMesh turned(std::initializer_list<Ring> rings, int corners, float crease = 0.6f) {
    std::vector<Outline> outlines;
    for (const auto &ring : rings) {
        auto &outline = outlines.emplace_back();
        for (int corner = 0; corner < corners; ++corner) {
            const Vec2 at = around(part_of(corner, corners)) * ring.radius;
            outline.push_back({at.y, ring.along, at.x});
        }
    }
    return kinetra::loft_mesh(outlines, crease);
}

kinetra::SurfaceMesh oval(float half_long, float half_wide) {
    constexpr int corners = 32;
    constexpr float thin = 0.001f;
    std::vector<Outline> outlines(2);
    for (int corner = 0; corner < corners; ++corner) {
        const Vec2 at = around(part_of(corner, corners));
        outlines[0].push_back({at.x * half_long, at.y * half_wide, 0});
        outlines[1].push_back({at.x * half_long, at.y * half_wide, thin});
    }
    return kinetra::loft_mesh(outlines);
}

kinetra::SurfaceMesh joined(std::initializer_list<kinetra::SurfaceMesh> meshes) {
    kinetra::SurfaceMesh all;
    for (const auto &each : meshes) {
        const auto first = static_cast<std::uint16_t>(all.mesh.vertices.size());
        all.mesh.vertices.insert(all.mesh.vertices.end(), each.mesh.vertices.begin(),
                                 each.mesh.vertices.end());
        for (const auto index : each.mesh.indices)
            all.mesh.indices.push_back(static_cast<std::uint16_t>(index + first));
    }
    return all;
}

kinetra::SurfaceMesh box(Vec3 center, Vec3 half) {
    return kinetra::surface_mesh(kinetra::Solid{kinetra::box_block(half), {center, {}}});
}

const kinetra::Quaternion upright = kinetra::rotation_between({0, 1, 0}, {0, 0, 1});

std::shared_ptr<const kinetra::LitMesh> lit(kinetra::SurfaceMesh mesh) {
    return std::make_shared<kinetra::LitMesh>(std::move(mesh));
}

Pose placed(const Pose &parent, const Pose &local) {
    return {kinetra::to_world(parent, local.position), parent.rotation * local.rotation};
}

}

Vec3 SeenBoard::middle() const {
    return pose.position + Vec3{0, 0, look::middle};
}

void BoardMotion::put(const kinetra::RollingState &board) {
    now_ = {.pose = board.pose(),
            .velocity = board.velocity,
            .axle_lean = board.axle_lean,
            .wheel_turn = now_.wheel_turn};
    before_ = now_;
}

void BoardMotion::ticked(const kinetra::RollingState &board, float seconds) {
    if (kinetra::length(board.pose().position - now_.pose.position) > look::jump) {
        put(board);
        return;
    }
    before_ = now_;
    now_ = {.pose = board.pose(),
            .velocity = board.velocity,
            .axle_lean = board.axle_lean,
            .wheel_turn =
                kinetra::wrapped_angle(before_.wheel_turn + board.forward_speed() * seconds / wheel_radius)};
}

SeenBoard BoardMotion::seen(float share) const {
    SeenBoard board{.pose = {kinetra::lerp(before_.pose.position, now_.pose.position, share),
                             kinetra::slerp(before_.pose.rotation, now_.pose.rotation, share)},
                    .velocity = kinetra::lerp(before_.velocity, now_.velocity, share),
                    .wheel_turn = kinetra::lerp_angle(before_.wheel_turn, now_.wheel_turn, share)};
    for (std::size_t axle = 0; axle < board.axle_lean.size(); ++axle)
        board.axle_lean[axle] = kinetra::lerp_angle(before_.axle_lean[axle], now_.axle_lean[axle], share);
    return board;
}

SkateboardModel::SkateboardModel()
    : grip_(lit(deck_layer(plies_top, grip_top))), plies_(lit(deck_layer(underside_top, plies_top))),
      underside_(lit(deck_layer(0, underside_top))),
      truck_(lit(joined({box({0, 0, deck_bottom - 0.004f}, {0.042f, 0.028f, 0.004f}),
                         box({0, 0, deck_bottom - 0.012f}, {0.024f, 0.018f, 0.005f})}))),
      hanger_(lit(joined({turned({{-0.122f, 0.004f}, {0.122f, 0.004f}}, 8), turned({{-0.078f, 0.007f},
                                                                                    {-0.05f, 0.010f},
                                                                                    {-0.02f, 0.017f},
                                                                                    {0.02f, 0.017f},
                                                                                    {0.05f, 0.010f},
                                                                                    {0.078f, 0.007f}},
                                                                                   12)}))),
      bushing_(lit(kinetra::placed_mesh(turned({{0.012f, 0.014f}, {0.036f, 0.014f}}, 14), {{}, upright}))),
      wheel_(lit(turned({{-0.017f, 0.014f},
                         {-0.017f, 0.022f},
                         {-0.012f, wheel_radius},
                         {0.012f, wheel_radius},
                         {0.017f, 0.022f},
                         {0.017f, 0.014f}},
                        24, 0.9f))),
      hub_(lit(turned({{-0.0185f, 0.012f}, {0.0185f, 0.012f}}, 5))),
      shadow_(lit(kinetra::placed_mesh(turned({{0, 0.17f}, {0.001f, 0.17f}}, 24), {{}, upright}))) {
}

void SkateboardModel::show(const SeenBoard &board, float sky, std::vector<kinetra::LitPiece> &pieces) const {
    const auto add = [&](const Shape &shape, kinetra::Color color, const Pose &local) {
        pieces.push_back(
            {.mesh = shape, .surface = {.color = color}, .pose = placed(board.pose, local), .sky = sky});
    };
    add(grip_, look::grip, {});
    add(plies_, look::plies, {});
    add(underside_, look::underside, {});
    for (std::size_t axle = 0; axle < board.axle_lean.size(); ++axle) {
        const float end = axle == 0 ? 1.f : -1.f, lean = board.axle_lean[axle];
        const Vec3 at{end * truck_reach, 0, 0};
        add(truck_, look::trucks, {at, {}});
        add(bushing_, look::bushings, {at, {}});
        const float steer = kinetra::RollingSettings{}.steer * lean * end;
        const Pose turned{at, kinetra::rotation_about({0, 0, 1}, steer) *
                                  kinetra::rotation_about({1, 0, 0}, lean)};
        add(hanger_, look::trucks, turned);
        const auto spin = kinetra::rotation_about({0, 1, 0}, board.wheel_turn);
        for (const float side : {wheel_reach, -wheel_reach}) {
            const Pose wheel = placed(turned, {{0, side, 0}, spin});
            add(wheel_, look::wheels, wheel);
            add(hub_, look::hubs, wheel);
        }
    }
}

void SkateboardModel::show_shadow(const kinetra::SolidScene &scene, const SeenBoard &board,
                                  std::vector<kinetra::LitPiece> &pieces) const {
    const Vec3 up = kinetra::rotated({0, 0, 1}, board.pose.rotation);
    const auto ground = scene.cast({board.pose.position + up * deck_bottom, {0, 0, -1}}, shadow_reach);
    if (!ground)
        return;
    const Vec3 normal = ground->surface.normal;
    pieces.push_back(
        {.mesh = shadow_,
         .surface = {.color = look::board_shadow},
         .pose = {ground->point() + normal * shadow_lift,
                  kinetra::normalized(kinetra::rotation_between(up, normal) * board.pose.rotation)}});
}

}
