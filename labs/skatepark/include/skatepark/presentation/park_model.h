#pragma once

#include "skatepark/park.h"
#include "skatepark/park_change.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/simulation/solid_scene.h>
#include <kinetra/view/surface_mesh.h>

#include <cstddef>
#include <vector>

namespace skatepark {

kinetra::Daylight daylight();

class ParkModel {
  public:
    explicit ParkModel(const Park &park);

    const std::vector<kinetra::LitPiece> &pieces() const { return pieces_; }
    std::size_t triangles() const;

    bool shaded() const { return part_ == shapes_.size(); }
    bool shade(const kinetra::SolidScene &scene, std::size_t vertices);

    void change(const Park &after, const ParkChange &change);

  private:
    struct Shape {
        kinetra::SurfaceMesh mesh;
        kinetra::Color color;
        std::vector<float> sky;
        bool lit{};
    };
    struct Group {
        std::vector<Shape> shapes;
        std::vector<kinetra::LitPiece> pieces;
    };

    void add(kinetra::SurfaceMesh mesh, kinetra::Color color);
    void add_slabs(const Part &part, kinetra::Color color);
    void add_land(const Park &park);
    void add(Group group);
    Group taken(std::size_t first, std::size_t last);
    void light();

    std::vector<Shape> shapes_;
    std::vector<kinetra::LitPiece> pieces_;
    std::vector<kinetra::Vec3> directions_;
    std::vector<std::size_t> starts_;
    std::size_t part_{};
};

std::size_t triangles_of(const Part &part);

}
