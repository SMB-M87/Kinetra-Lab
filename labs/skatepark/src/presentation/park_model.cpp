#include "skatepark/presentation/park_model.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"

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
        for (const auto &[at, normal] : shape.mesh.mesh.vertices) {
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

std::size_t slabs_in(float length) {
    std::size_t slabs = 1;
    while (length / static_cast<float>(slabs) > slab_side)
        ++slabs;
    return slabs;
}

}

kinetra::Daylight daylight() {
    return {.toward_sun = {look::sun_east, look::sun_north, look::sun_up},
            .sun = look::toward_sun_color,
            .sun_strength = look::sun_strength,
            .zenith = look::zenith,
            .horizon = look::horizon,
            .ground = look::ground_light,
            .sky_strength = look::sky_strength,
            .haze = {.begins = look::haze_begins, .full = look::haze_full}};
}

ParkModel::ParkModel(const Park &park) : directions_(kinetra::sky_directions(look::sky_directions)) {
    for (const auto &part : park) {
        starts_.push_back(shapes_.size());
        for (const auto &each : solids(part)) {
            const bool tube = std::holds_alternative<kinetra::Tube>(each.solid.shape());
            const bool field = std::holds_alternative<kinetra::Field>(each.solid.shape());
            kinetra::MeshFineness fineness{.deviation = look::detail};
            if (!tube && part.kind != PartKind::ground)
                fineness.longest_edge = field ? look::grass_shade_every : look::shade_every;
            const auto mesh = without_underside(kinetra::surface_mesh(each.solid, fineness));
            const auto color = look::color(each.surface);
            if (part.kind == PartKind::ground) {
                add(kept(mesh, [](const Triangle &side) { return side.normal.z < level_enough; }), color);
                add_slabs(part, color);
            } else {
                add(mesh, color);
            }
        }
    }
    starts_.push_back(shapes_.size());
    add_land(park);
}

void ParkModel::add(kinetra::SurfaceMesh mesh, kinetra::Color color) {
    pieces_.push_back({.mesh = std::make_shared<kinetra::LitMesh>(mesh), .surface = {.color = color}});
    shapes_.push_back({std::move(mesh), color, {}});
}

void ParkModel::add_slabs(const Part &part, kinetra::Color color) {
    const auto box = extent(part);
    const auto across = slabs_in(box.max.x - box.min.x), along = slabs_in(box.max.y - box.min.y);
    const Vec3 half{(box.max.x - box.min.x) / static_cast<float>(2 * across),
                    (box.max.y - box.min.y) / static_cast<float>(2 * along), ground_depth / 2};
    for (std::size_t row = 0; row < along; ++row)
        for (std::size_t column = 0; column < across; ++column) {
            const Vec3 middle{box.min.x + half.x * static_cast<float>(2 * column + 1),
                              box.min.y + half.y * static_cast<float>(2 * row + 1), -half.z};
            const kinetra::Solid slab{kinetra::box_block(half), {middle, {}}};
            const auto top = kept(kinetra::surface_mesh(slab, {look::detail, look::shade_every}),
                                  [](const Triangle &each) { return each.normal.z > level_enough; });
            add(kinetra::placed_mesh(top, pose(part)),
                part.surface != Surface::asphalt || (row + column) % 2 == 0
                    ? color
                    : dimmed(color, look::slab_shade));
        }
}

void ParkModel::add_land(const Park &park) {
    for (const auto &each : land_around(park))
        add(kept(kinetra::surface_mesh(each, {.deviation = look::detail}),
                 [](const Triangle &side) { return side.normal.z > level_enough; }),
            look::grass);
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
        const auto now = left.first(std::min(vertices, left.size()));
        const auto seen = kinetra::sky_seen(scene, now, directions_);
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
