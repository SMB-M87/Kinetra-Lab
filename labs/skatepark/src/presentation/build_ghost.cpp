#include "skatepark/presentation/build_ghost.h"

#include "skatepark/builder.h"
#include "skatepark/look.h"
#include "skatepark/pieces.h"

#include <kinetra/view/surface_mesh.h>

#include <cstdint>
#include <limits>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float over_the_surface = 0.012f, coarse = 0.01f;
constexpr std::size_t most_vertices = std::numeric_limits<std::uint16_t>::max();

void append(kinetra::SurfaceMesh &to, const kinetra::Mesh &from) {
    const auto first = to.mesh.vertices.size();
    to.mesh.vertices.insert(to.mesh.vertices.end(), from.vertices.begin(), from.vertices.end());
    for (const auto index : from.indices)
        to.mesh.indices.push_back(static_cast<std::uint16_t>(first + index));
}

kinetra::Mesh swollen(const kinetra::Solid &solid) {
    auto mesh = kinetra::surface_mesh(solid, {.deviation = coarse}).mesh;
    for (auto &[at, normal] : mesh.vertices)
        at = at + normal * over_the_surface;
    return mesh;
}

kinetra::Mesh box(Vec3 middle, Vec3 half) {
    return kinetra::surface_mesh(kinetra::Solid{kinetra::box_block(half), {middle, {}}}).mesh;
}

}

void Ghost::show(const std::vector<Part> &parts, kinetra::Color color,
                 std::vector<kinetra::LitPiece> &pieces) {
    if (parts != parts_) {
        parts_ = parts;
        std::vector<kinetra::SurfaceMesh> whole;
        for (const auto &part : parts_)
            for (const auto &each : solids(part)) {
                const auto mesh = swollen(each.solid);
                if (whole.empty() || whole.back().mesh.vertices.size() + mesh.vertices.size() > most_vertices)
                    whole.emplace_back();
                append(whole.back(), mesh);
            }
        meshes_.clear();
        for (auto &mesh : whole)
            meshes_.push_back(std::make_shared<kinetra::LitMesh>(std::move(mesh)));
    }
    for (const auto &mesh : meshes_)
        pieces.push_back({.mesh = mesh, .surface = {.color = color}});
}

StartFlag::StartFlag() {
    constexpr float tall = 1.8f, thin = 0.025f, cloth_long = 0.3f, cloth_high = 0.16f, plate = 0.35f;
    kinetra::SurfaceMesh flag;
    append(flag, box({0, 0, thin}, {plate, plate, thin}));
    append(flag, box({0, 0, tall / 2}, {thin, thin, tall / 2}));
    append(flag, box({cloth_long, 0, tall - cloth_high}, {cloth_long, thin / 2, cloth_high}));
    mesh_ = std::make_shared<kinetra::LitMesh>(std::move(flag));
}

void StartFlag::show(const kinetra::Pose &start, std::vector<kinetra::LitPiece> &pieces) const {
    pieces.push_back({.mesh = mesh_, .surface = {.color = look::start_flag}, .pose = start});
}

FloorMark::FloorMark() {
    constexpr float half = placing_grid / 2;
    kinetra::SurfaceMesh mark;
    append(mark, box({0, 0, over_the_surface}, {half, half, over_the_surface}));
    mesh_ = std::make_shared<kinetra::LitMesh>(std::move(mark));
}

void FloorMark::show(Vec3 at, kinetra::Color color, std::vector<kinetra::LitPiece> &pieces) const {
    pieces.push_back({.mesh = mesh_, .surface = {.color = color}, .pose = {at, {}}});
}

}
