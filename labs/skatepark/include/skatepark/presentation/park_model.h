#pragma once

#include "skatepark/park.h"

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

  private:
    struct Shape {
        kinetra::SurfaceMesh mesh;
        kinetra::Color color;
        std::vector<float> sky;
    };

    void add(kinetra::SurfaceMesh mesh, kinetra::Color color);
    void add_slabs(const Part &part, kinetra::Color color);
    void add_land(const Park &park);

    std::vector<Shape> shapes_;
    std::vector<kinetra::LitPiece> pieces_;
    std::vector<kinetra::Vec3> directions_;
    std::size_t part_{};
};

}
