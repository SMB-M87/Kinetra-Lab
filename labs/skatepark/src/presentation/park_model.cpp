#include "skatepark/presentation/park_model.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"

#include <kinetra/view/sky_light.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float under_the_park = 0.15f, slopes_out = 30, level_enough = 0.9f, slab_side = 3;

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

HeightGrid flat_land(const kinetra::Aabb &extent) {
    return {.across = {extent.min.x, extent.max.x},
            .along = {extent.min.y, extent.max.y},
            .heights = std::vector<float>(4, -under_the_park)};
}

std::vector<float> widened(const std::vector<float> &lines) {
    std::vector<float> wide{lines.front() - look::land_reaches, lines.front() - slopes_out};
    wide.insert(wide.end(), lines.begin(), lines.end());
    wide.insert(wide.end(), {lines.back() + slopes_out, lines.back() + look::land_reaches});
    return wide;
}

kinetra::SurfaceMesh land_around(const HeightGrid &grid) {
    constexpr std::size_t added = 2;
    const std::size_t columns = grid.across.size(), rows = grid.along.size();
    std::vector<float> heights;
    for (std::size_t row = 0; row < rows + 2 * added; ++row)
        for (std::size_t column = 0; column < columns + 2 * added; ++column) {
            const bool out =
                row < added || column < added || row >= rows + added || column >= columns + added;
            heights.push_back(out ? -under_the_park : grid.at(column - added, row - added));
        }
    const float bottom = std::min(std::ranges::min(grid.heights), -under_the_park) - ground_depth;
    const kinetra::Field field{{.x = widened(grid.across), .y = widened(grid.along), .bottom = bottom},
                               std::move(heights)};
    return kinetra::surface_mesh(field, {.deviation = look::detail});
}

kinetra::Color dimmed(kinetra::Color color, float share) {
    return {color.r * share, color.g * share, color.b * share, color.a};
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
    for (const auto &part : park)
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
                (row + column) % 2 == 0 ? color : dimmed(color, look::slab_shade));
        }
}

void ParkModel::add_land(const Park &park) {
    const auto terrain = std::ranges::find(park, PartKind::terrain, &Part::kind);
    const bool found = terrain != park.end();
    const auto grid = found ? terrain->grid : flat_land(park_extent(park));
    const kinetra::Aabb inside{{grid.across.front(), grid.along.front()},
                               {grid.across.back(), grid.along.back()}};
    const auto around = kept(land_around(grid), [&](const Triangle &each) {
        const bool within = each.middle.x > inside.min.x && each.middle.x < inside.max.x &&
                            each.middle.y > inside.min.y && each.middle.y < inside.max.y;
        return each.normal.z > 0 && (!found || !within);
    });
    add(kinetra::placed_mesh(around, found ? pose(*terrain) : kinetra::Pose{}), look::grass);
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
    for (std::size_t i = 0; i < shapes_.size(); ++i)
        pieces_[i].mesh = std::make_shared<kinetra::LitMesh>(shapes_[i].mesh, shapes_[i].sky);
    return true;
}

}
