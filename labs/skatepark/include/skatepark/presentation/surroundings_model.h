#pragma once

#include "skatepark/look.h"
#include "skatepark/surroundings.h"

#include <kinetra/runtime/lit_scene.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace skatepark {

class SurroundingsModel {
  public:
    explicit SurroundingsModel(Surroundings around);

    std::vector<kinetra::LitPiece> pieces(look::Hour hour) const;
    std::size_t triangles() const;
    const Surroundings &around() const { return around_; }

  private:
    Surroundings around_;
    using Shape = std::shared_ptr<const kinetra::LitMesh>;
    Shape round_, slender_, trunks_, shade_, walls_, roofs_, windows_;
};

}
