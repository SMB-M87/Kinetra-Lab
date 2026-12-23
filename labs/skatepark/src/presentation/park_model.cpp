#include "skatepark/presentation/park_model.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/paints.h"

#include <kinetra/view/sky_light.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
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

template <class Shapes> std::optional<kinetra::Aabb3> around(const Shapes &shapes) {
    std::optional<kinetra::Aabb3> box;
    for (const auto &shape : shapes)
        for (const auto &vertex : shape.mesh.mesh.vertices) {
            const auto at = kinetra::to_world(shape.pose, vertex.position);
            if (!box)
                box = {at, at};
            box->min = {std::min(box->min.x, at.x), std::min(box->min.y, at.y), std::min(box->min.z, at.z)};
            box->max = {std::max(box->max.x, at.x), std::max(box->max.y, at.y), std::max(box->max.z, at.z)};
        }
    return box;
}

bool shades(const kinetra::Aabb3 &one, const kinetra::Aabb3 &other) {
    constexpr float reach = look::change_shades;
    return one.min.x < other.max.x + reach && other.min.x < one.max.x + reach &&
           one.min.y < other.max.y + reach && other.min.y < one.max.y + reach;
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
        starts_.push_back(shapes_.size());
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
    starts_.push_back(shapes_.size());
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
    light();
    return true;
}

void ParkModel::light() {
    for (std::size_t i = 0; i < shapes_.size(); ++i)
        if (auto &shape = shapes_[i]; !shape.lit && shape.sky.size() == shape.mesh.mesh.vertices.size()) {
            pieces_[i].mesh = std::make_shared<kinetra::LitMesh>(shape.mesh, shape.sky);
            shape.lit = true;
        }
}

ParkModel::Group ParkModel::taken(std::size_t first, std::size_t last) {
    const auto from = static_cast<std::ptrdiff_t>(first), to = static_cast<std::ptrdiff_t>(last);
    return {{std::make_move_iterator(shapes_.begin() + from), std::make_move_iterator(shapes_.begin() + to)},
            {std::make_move_iterator(pieces_.begin() + from), std::make_move_iterator(pieces_.begin() + to)}};
}

void ParkModel::add(Group group) {
    std::ranges::move(group.shapes, std::back_inserter(shapes_));
    std::ranges::move(group.pieces, std::back_inserter(pieces_));
}

void ParkModel::change(const Park &after, const ParkChange &change) {
    std::vector<Group> groups(after.size());
    std::vector<kinetra::Aabb3> changed;
    const auto note = [&](const Group &group) {
        if (const auto box = around(group.shapes))
            changed.push_back(*box);
    };
    for (std::size_t now = 0; now < after.size(); ++now)
        if (const auto old = change.kept[now])
            groups[now] = taken(starts_[*old], starts_[*old + 1]);
    for (std::size_t old = 0; old + 1 < starts_.size(); ++old)
        if (std::ranges::find(change.kept, std::optional{old}) == change.kept.end())
            note(taken(starts_[old], starts_[old + 1]));
    auto land = change.land ? Group{} : taken(starts_.back(), shapes_.size());
    for (std::size_t now = 0; now < after.size(); ++now)
        if (!change.kept[now]) {
            ParkModel alone(Park{after[now]});
            groups[now] = alone.taken(0, alone.starts_.back());
            note(groups[now]);
        }
    shapes_.clear();
    pieces_.clear();
    starts_.clear();
    for (auto &group : groups) {
        starts_.push_back(shapes_.size());
        add(std::move(group));
    }
    starts_.push_back(shapes_.size());
    if (change.land)
        add_land(after);
    else
        add(std::move(land));
    light();
    for (auto &shape : shapes_) {
        const auto box = around(std::span(&shape, 1));
        if (box && std::ranges::any_of(changed, [&](const auto &each) { return shades(each, *box); })) {
            shape.sky.clear();
            shape.lit = false;
        }
    }
    part_ = 0;
}

std::size_t triangles_of(const Part &part) {
    return ParkModel(Park{part}).triangles() - ParkModel(Park{}).triangles();
}

}
