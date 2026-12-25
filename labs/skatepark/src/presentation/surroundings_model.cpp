#include "skatepark/presentation/surroundings_model.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/solid3.h>
#include <kinetra/view/surface_mesh.h>

#include <cstdint>
#include <initializer_list>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;

constexpr float roundness = 0.22f, ball = 0.05f;
constexpr float shade_lift = 0.06f, shade_wider = 1.15f;
constexpr int shade_corners = 8;
constexpr float roof_over = 0.4f, roof_height = 0.35f;
constexpr float storey = 3, window_every = 6, window_out = 0.12f;
constexpr Vec2 window_half{1.3f, 0.8f};

void append(kinetra::SurfaceMesh &all, const kinetra::SurfaceMesh &more) {
    const auto first = all.mesh.vertices.size();
    all.mesh.vertices.insert(all.mesh.vertices.end(), more.mesh.vertices.begin(), more.mesh.vertices.end());
    for (const auto index : more.mesh.indices)
        all.mesh.indices.push_back(static_cast<std::uint16_t>(index + first));
}

void append_ball(kinetra::SurfaceMesh &all, Vec3 low, Vec3 high, float radius) {
    append(all, kinetra::surface_mesh(kinetra::tube_between(low, high, radius),
                                      {.deviation = roundness * radius}));
}

void append_box(kinetra::SurfaceMesh &all, const kinetra::Pose &pose, Vec3 half) {
    append(all, kinetra::surface_mesh(kinetra::Solid{kinetra::box_block(half), pose}));
}

void append_shade(kinetra::SurfaceMesh &all, Vec3 middle, float radius) {
    const auto first = all.mesh.vertices.size();
    all.mesh.vertices.push_back({middle, {0, 0, 1}});
    for (std::size_t corner = 0; corner < shade_corners; ++corner) {
        const float turn = 4 * kinetra::asin(1) * static_cast<float>(corner) / shade_corners;
        all.mesh.vertices.push_back(
            {middle + kinetra::at_height(kinetra::unit_vector(turn) * radius, 0), {0, 0, 1}});
        for (const auto index : {std::size_t{0}, 1 + corner, 1 + (corner + 1) % shade_corners})
            all.mesh.indices.push_back(static_cast<std::uint16_t>(first + index));
    }
}

void append_window(kinetra::SurfaceMesh &all, Vec3 middle, Vec3 across, Vec3 out) {
    const auto first = all.mesh.vertices.size();
    const Vec3 aside = across * window_half.x, up{0, 0, window_half.y};
    for (const Vec3 corner : {-aside - up, aside - up, aside + up, up - aside})
        all.mesh.vertices.push_back({middle + corner, out});
    for (const std::size_t index : std::initializer_list<std::size_t>{0, 1, 2, 0, 2, 3})
        all.mesh.indices.push_back(static_cast<std::uint16_t>(first + index));
}

void append_windows(kinetra::SurfaceMesh &all, const House &house) {
    for (const Vec3 out : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{-1, 0, 0}, Vec3{0, -1, 0}}) {
        const Vec3 across{-out.y, out.x, 0};
        const float reach = out.x != 0 ? house.half.x : house.half.y;
        const float half = out.x != 0 ? house.half.y : house.half.x;
        for (float up = storey / 2 - house.half.z; up < house.half.z; up += storey)
            for (float aside = window_every / 2; aside + window_half.x < half; aside += window_every)
                for (const float side : {-aside, aside}) {
                    const Vec3 local = out * (reach + window_out) + across * side + Vec3{0, 0, up};
                    append_window(all, kinetra::to_world(house.pose, local),
                                  kinetra::rotated(across, house.pose.rotation),
                                  kinetra::rotated(out, house.pose.rotation));
                }
    }
}

std::shared_ptr<const kinetra::LitMesh> lit(kinetra::SurfaceMesh mesh) {
    return std::make_shared<kinetra::LitMesh>(std::move(mesh));
}

}

SurroundingsModel::SurroundingsModel(Surroundings around) : around_(std::move(around)) {
    kinetra::SurfaceMesh round, slender, trunks, shade, walls, roofs, windows;
    for (const auto &tree : around_.trees) {
        const Vec3 up{0, 0, 1}, top = tree.foot + up * tree.height;
        const float radius = tree.crown;
        append(trunks, kinetra::surface_mesh(kinetra::tube_between(tree.foot, tree.foot + up * tree.trunk(),
                                                                   tree.trunk_radius()),
                                             {.deviation = tree.trunk_radius() * 0.8f}));
        if (tree.slender) {
            append_ball(slender, tree.foot + up * (tree.trunk() + radius / 2), top - up * radius, radius);
        } else {
            const Vec3 lean{radius / 2, tree.height > 10 ? radius / 3 : -radius / 3, 0};
            const Vec3 middle = tree.foot + up * (tree.trunk() + radius * 0.8f);
            if (tree.ring == 0) {
                append_ball(round, middle - lean, middle - lean + up * ball, radius * 0.85f);
                append_ball(round, middle + lean + up * radius * 0.6f,
                            middle + lean + up * radius * (0.6f + ball), radius * 0.8f);
            } else {
                append_ball(round, middle, top - up * radius, radius);
            }
        }
        append_shade(shade, tree.foot + up * shade_lift, radius * shade_wider);
    }
    for (const auto &house : around_.houses) {
        append_box(walls, house.pose, house.half);
        append_box(roofs, {kinetra::to_world(house.pose, {0, 0, house.half.z}), house.pose.rotation},
                   {house.half.x + roof_over, house.half.y + roof_over, roof_height});
        append_windows(windows, house);
    }
    round_ = lit(std::move(round));
    slender_ = lit(std::move(slender));
    trunks_ = lit(std::move(trunks));
    shade_ = lit(std::move(shade));
    walls_ = lit(std::move(walls));
    roofs_ = lit(std::move(roofs));
    windows_ = lit(std::move(windows));
}

std::vector<kinetra::LitPiece> SurroundingsModel::pieces(look::Hour hour) const {
    using kinetra::Material;
    return {{.mesh = round_, .surface = {look::leaves, Material::grass, {}}},
            {.mesh = slender_, .surface = {look::dark_leaves, Material::grass, {}}},
            {.mesh = trunks_, .surface = {look::bark}},
            {.mesh = shade_, .surface = {look::under_trees, Material::grass, {}}},
            {.mesh = walls_, .surface = {look::walls, Material::concrete, {}}},
            {.mesh = roofs_, .surface = {look::roofs}},
            {.mesh = windows_, .surface = {look::sky(hour).windows}}};
}

std::size_t SurroundingsModel::triangles() const {
    std::size_t indices = 0;
    for (const auto &shape : {round_, slender_, trunks_, shade_, walls_, roofs_, windows_})
        indices += shape->mesh().indices.size();
    return indices / 3;
}

}
