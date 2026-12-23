#pragma once

#include "skatepark/park.h"

#include <kinetra/runtime/lit_scene.h>

#include <memory>
#include <vector>

namespace skatepark {

class Ghost {
  public:
    void show(const std::vector<Part> &parts, kinetra::Color color, std::vector<kinetra::LitPiece> &pieces);

  private:
    std::vector<Part> parts_;
    std::vector<std::shared_ptr<const kinetra::LitMesh>> meshes_;
};

class StartFlag {
  public:
    StartFlag();
    void show(const kinetra::Pose &start, std::vector<kinetra::LitPiece> &pieces) const;

  private:
    std::shared_ptr<const kinetra::LitMesh> mesh_;
};

class FloorMark {
  public:
    FloorMark();
    void show(kinetra::Vec3 at, kinetra::Color color, std::vector<kinetra::LitPiece> &pieces) const;

  private:
    std::shared_ptr<const kinetra::LitMesh> mesh_;
};

}
