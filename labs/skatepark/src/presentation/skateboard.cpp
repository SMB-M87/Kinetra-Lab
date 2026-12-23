#include "skatepark/presentation/skateboard.h"

#include "skatepark/look.h"
#include "skatepark/presentation/murals.h"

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
constexpr float deck_bottom = kinetra::RollingSettings{}.board_height, underside_top = 0.0025f,
                plies_top = 0.0095f, grip_top = 0.0115f;
constexpr float narrowest = 0.12f;
constexpr int cap_rows = 6, straight_rows = 6, across = 4;

constexpr float truck_reach = kinetra::RollingSettings{}.wheelbase / 2,
                wheel_reach = kinetra::RollingSettings{}.track / 2;
constexpr float wheel_radius = kinetra::RollingSettings{}.wheel_radius;
constexpr float shadow_half_length = 0.42f, shadow_half_width = 0.16f, shadow_core = 0.55f;
constexpr float shadow_lift = 0.008f, shadow_reach = 6, shadow_step = 0.12f, shadow_bends = 0.5f;
constexpr int shadow_slices = 5, slice_rows = 8;
constexpr float slice_length = 2 * shadow_half_length / shadow_slices;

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
            outline.emplace_back(row.x, y, deck_bottom + rise(row.x) + height + hollow * share * share);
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
            outline.emplace_back(at.y, ring.along, at.x);
        }
    }
    return kinetra::loft_mesh(outlines, crease);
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

float shadow_edge(float share, float reach) {
    return share < reach ? shadow_half_width * reach * kinetra::unit_vector(kinetra::asin(share / reach)).x
                         : 0;
}

float ring_reach(std::size_t ring) {
    constexpr auto last = static_cast<float>(look::shadow_strengths.size() - 1);
    return shadow_core + (1 - shadow_core) * static_cast<float>(ring) / last;
}

kinetra::SurfaceMesh shadow_slice(int slice, std::size_t ring) {
    kinetra::SurfaceMesh mesh;
    const auto at = [&](float x, float y) { mesh.mesh.vertices.push_back({{x, y, 0}, {0, 0, 1}}); };
    for (int row = 0; row <= slice_rows; ++row) {
        const float x = slice_length * (part_of(row, slice_rows) - 0.5f);
        const float share =
            std::min(std::abs(x + slice_length * static_cast<float>(slice)) / shadow_half_length, 1.f);
        const float outer = shadow_edge(share, ring_reach(ring));
        const float inner = ring == 0 ? 0 : shadow_edge(share, ring_reach(ring - 1));
        for (const float y : {-outer, -inner, inner, outer})
            at(x, y);
    }
    for (int row = 0; row < slice_rows; ++row)
        for (const int side : {0, 2}) {
            const int first = 4 * row + side;
            for (const int corner : {first, first + 4, first + 5, first, first + 5, first + 1})
                mesh.mesh.indices.push_back(static_cast<std::uint16_t>(corner));
        }
    return mesh;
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
                        14, 0.9f))),
      hub_(lit(turned({{-0.0185f, 0.012f}, {0.0185f, 0.012f}}, 5))) {
    for (int slice = 0; slice <= shadow_slices / 2; ++slice)
        for (std::size_t ring = 0; ring < look::shadow_strengths.size(); ++ring)
            shadow_.push_back(lit(shadow_slice(slice, ring)));
}

void SkateboardModel::show(const SeenBoard &board, float sky, std::vector<kinetra::LitPiece> &pieces) const {
    const auto add = [&](const Shape &shape, kinetra::Color color, const Pose &local) {
        pieces.push_back(
            {.mesh = shape, .surface = {.color = color}, .pose = placed(board.pose, local), .sky = sky});
    };
    add(grip_, look::grip, {});
    add(plies_, look::plies, {});
    add(underside_, look::underside, {});
    pieces.back().surface.mural = mural(Art::board, {0, 0, deck_bottom}, {2 * half_length, 0, 0},
                                        {0, -2 * half_width, 0}, 2 * half_width);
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
    const Pose middle{ground->point(),
                      kinetra::normalized(kinetra::rotation_between(up, normal) * board.pose.rotation)};
    constexpr std::size_t rings = look::shadow_strengths.size();
    const auto half_turn = kinetra::rotation_between({1, 0, 0}, {-1, 0, 0});
    for (int slice = -shadow_slices / 2; slice <= shadow_slices / 2; ++slice) {
        const Vec3 above =
            kinetra::to_world(middle, {slice_length * static_cast<float>(slice), 0, shadow_step});
        const auto under = scene.cast({above, -normal}, 2 * shadow_step);
        if (!under || kinetra::dot(under->surface.normal, normal) < shadow_bends)
            continue;
        const Vec3 out = under->surface.normal;
        const auto along = kinetra::rotation_between(normal, out) * middle.rotation;
        const Pose at{under->point() + out * shadow_lift,
                      kinetra::normalized(slice < 0 ? along * half_turn : along)};
        const auto shape = static_cast<std::size_t>(std::abs(slice)) * rings;
        for (std::size_t ring = 0; ring < rings; ++ring) {
            auto color = look::board_shadow;
            color.a = look::shadow_strengths[ring];
            pieces.push_back({.mesh = shadow_[shape + ring], .surface = {.color = color}, .pose = at});
        }
    }
}

}
