#include "skatepark/presentation/park_model.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/paints.h"

#include <kinetra/view/sky_light.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float level_enough = 0.9f, slab_side = 3;

struct Triangle {
    Vec3 middle, normal;
    float highest;
};

template <class Keep> kinetra::SurfaceMesh kept(const kinetra::SurfaceMesh &from, Keep keep) {
    constexpr std::uint16_t unused = 0xffff;
    const auto &vertices = from.mesh.vertices;
    const auto &indices = from.mesh.indices;
    kinetra::SurfaceMesh to;
    std::vector<std::uint16_t> moved(vertices.size(), unused);
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const auto &a = vertices[indices[i]], &b = vertices[indices[i + 1]], &c = vertices[indices[i + 2]];
        if (!keep(Triangle{(a.position + b.position + c.position) / 3,
                           kinetra::normalized(a.normal + b.normal + c.normal),
                           std::max({a.position.z, b.position.z, c.position.z})}))
            continue;
        for (std::size_t corner = i; corner < i + 3; ++corner) {
            auto &now = moved[indices[corner]];
            if (now == unused) {
                now = static_cast<std::uint16_t>(to.mesh.vertices.size());
                to.mesh.vertices.push_back(vertices[indices[corner]]);
                if (!from.places.empty())
                    to.places.push_back(from.places[indices[corner]]);
            }
            to.mesh.indices.push_back(now);
        }
    }
    return to;
}

kinetra::SurfaceMesh without_underside(const kinetra::SurfaceMesh &mesh) {
    return kept(
        mesh, [](const Triangle &each) { return each.normal.z > -level_enough || each.highest > touching; });
}

kinetra::Color dimmed(kinetra::Color color, float share) {
    return {color.r * share, color.g * share, color.b * share, color.a};
}

kinetra::SurfaceMesh seen_from(const kinetra::Pose &pose, kinetra::SurfaceMesh mesh) {
    for (auto &[position, normal] : mesh.mesh.vertices) {
        position = kinetra::to_local(pose, position);
        normal = kinetra::to_local({{}, pose.rotation}, normal);
    }
    return mesh;
}

kinetra::Mural seen_from(const kinetra::Pose &pose, kinetra::Mural mural) {
    mural.center = kinetra::to_local(pose, mural.center);
    mural.across = kinetra::to_local({{}, pose.rotation}, mural.across);
    mural.up = kinetra::to_local({{}, pose.rotation}, mural.up);
    return mural;
}

kinetra::Pose along_length(const Part &part, std::size_t which, kinetra::Pose pose) {
    if (part.kind != PartKind::down_rail || which != 0)
        return pose;
    const auto box = extent(part);
    const Vec3 down{box.max.x - box.min.x, 0, -part.sizes[Size::drop]};
    const auto turned = skatepark::pose(part).rotation;
    pose.rotation = kinetra::rotation_between({1, 0, 0}, kinetra::normalized(kinetra::rotated(down, turned)));
    return pose;
}

std::size_t facing(const std::vector<Paint> &paints, Vec3 normal) {
    std::size_t each = 0;
    while (each < paints.size() && kinetra::dot(paints[each].toward, normal) < paints[each].straight)
        ++each;
    return each;
}

std::size_t slabs_in(float length) {
    std::size_t slabs = 1;
    while (length / static_cast<float>(slabs) > slab_side)
        ++slabs;
    return slabs;
}

}

ParkModel::ParkModel(const Park &park) : directions_(kinetra::sky_directions(look::sky_directions)) {
    for (const auto &part : park) {
        std::size_t which = 0;
        for (const auto &each : solids(part)) {
            const bool tube = std::holds_alternative<kinetra::Tube>(each.solid.shape());
            const bool field = std::holds_alternative<kinetra::Field>(each.solid.shape());
            kinetra::MeshFineness fineness{.deviation = look::detail};
            if (!tube && part.kind != PartKind::ground)
                fineness.longest_edge = field ? look::grass_shade_every : look::shade_every;
            const auto mesh = without_underside(kinetra::surface_mesh(each.solid, fineness));
            const auto surface = look::surface(each.surface);
            if (part.kind == PartKind::ground) {
                add(kept(mesh, [](const Triangle &side) { return side.normal.z < level_enough; }), surface);
                add_slabs(part, surface);
            } else {
                add_painted(part, which++, each.solid, mesh, surface);
            }
        }
    }
    add_land(park);
}

void ParkModel::add(kinetra::SurfaceMesh mesh, const kinetra::Surface &surface, const kinetra::Pose &pose) {
    if (mesh.mesh.indices.empty())
        return;
    pieces_.push_back({.mesh = std::make_shared<kinetra::LitMesh>(mesh), .surface = surface, .pose = pose});
    shapes_.push_back({std::move(mesh), pose, {}});
}

void ParkModel::add_painted(const Part &part, std::size_t which, const kinetra::Solid &solid,
                            const kinetra::SurfaceMesh &mesh, const kinetra::Surface &surface) {
    if (surface.material == kinetra::Material::metal || surface.material == kinetra::Material::wood) {
        auto along = surface;
        const auto grain = along_length(part, which, solid.pose());
        if (const auto mural = coping_paint(part, solid))
            along.mural = seen_from(grain, *mural);
        add(seen_from(grain, mesh), along, grain);
        return;
    }
    const auto paints = part_paints(part, which);
    if (paints.empty())
        add(mesh, surface);
    for (std::size_t each = 0; each < paints.size(); ++each) {
        auto painted = surface;
        painted.mural = paints[each].mural;
        add(kept(mesh, [&](const Triangle &side) { return facing(paints, side.normal) == each; }), painted);
    }
    if (!paints.empty())
        add(kept(mesh, [&](const Triangle &side) { return facing(paints, side.normal) == paints.size(); }),
            surface);
}

void ParkModel::add_slabs(const Part &part, const kinetra::Surface &surface) {
    const auto box = extent(part);
    const auto across = slabs_in(box.max.x - box.min.x), along = slabs_in(box.max.y - box.min.y);
    const Vec3 half{(box.max.x - box.min.x) / static_cast<float>(2 * across),
                    (box.max.y - box.min.y) / static_cast<float>(2 * along), ground_depth / 2};
    auto plain = surface;
    if (const auto paints = part_paints(part, 0); !paints.empty())
        plain.mural = paints.front().mural;
    auto darker = plain;
    if (part.surface == Surface::asphalt)
        darker.color = dimmed(surface.color, look::slab_shade);
    for (std::size_t row = 0; row < along; ++row)
        for (std::size_t column = 0; column < across; ++column) {
            const Vec3 middle{box.min.x + half.x * static_cast<float>(2 * column + 1),
                              box.min.y + half.y * static_cast<float>(2 * row + 1), -half.z};
            const kinetra::Solid slab{kinetra::box_block(half), {middle, {}}};
            const auto top = kept(kinetra::surface_mesh(slab, {look::detail, look::shade_every}),
                                  [](const Triangle &each) { return each.normal.z > level_enough; });
            add(kinetra::placed_mesh(top, pose(part)), (row + column) % 2 == 0 ? plain : darker);
        }
}

void ParkModel::add_land(const Park &park) {
    for (const auto &each : land_around(park))
        add(kept(kinetra::surface_mesh(each, {.deviation = look::detail}),
                 [](const Triangle &side) { return side.normal.z > level_enough; }),
            look::surface(Surface::grass));
}

std::size_t ParkModel::triangles() const {
    std::size_t indices = 0;
    for (const auto &shape : shapes_)
        indices += shape.mesh.mesh.indices.size();
    return indices / 3;
}

bool ParkModel::shade(const kinetra::SolidScene &scene, std::size_t vertices) {
    if (shaded())
        return false;
    while (vertices > 0 && !shaded()) {
        auto &shape = shapes_[part_];
        const auto left = std::span(shape.mesh.mesh.vertices).subspan(shape.sky.size());
        std::vector<kinetra::MeshVertex> now;
        for (const auto &[position, normal] : left.first(std::min(vertices, left.size())))
            now.push_back(
                {kinetra::to_world(shape.pose, position), kinetra::rotated(normal, shape.pose.rotation)});
        const auto seen = kinetra::sky_seen(scene, now, directions_, look::sky_reach);
        shape.sky.insert(shape.sky.end(), seen.begin(), seen.end());
        vertices -= now.size();
        if (now.size() == left.size())
            ++part_;
    }
    if (!shaded())
        return false;
    for (std::size_t i = 0; i < shapes_.size(); ++i)
        pieces_[i].mesh = std::make_shared<kinetra::LitMesh>(shapes_[i].mesh, shapes_[i].sky);
    return true;
}

}
