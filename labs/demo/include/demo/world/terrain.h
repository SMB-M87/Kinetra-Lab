#pragma once

#include <kinetra/simulation/chunk_cache.h>
#include <kinetra/simulation/physics.h>

#include <cstdint>
#include <vector>

namespace demo {

class Terrain {
  public:
    static constexpr float chunk_size = 32;
    static constexpr float coordinate_limit = 200000;
    static constexpr int maximum_chunks = 4096;
    using Coordinate = kinetra::ChunkCoordinate;
    using Chunks = kinetra::ChunkCache<std::vector<kinetra::Body>>::Chunks;

    explicit Terrain(std::uint32_t seed) : seed_(seed) {}
    const Chunks &chunks() const { return cache_.chunks(); }
    kinetra::Aabb area(Coordinate coordinate) const { return cache_.area(coordinate); }
    Coordinate chunk_of(kinetra::Vec2 point) const { return cache_.chunk_of(point); }
    std::uint32_t seed() const { return seed_; }

    bool blocked(const kinetra::Body &body) const;

    bool update(kinetra::Aabb view, int margin = 1);

  private:
    std::uint32_t seed_;
    kinetra::ChunkCache<std::vector<kinetra::Body>> cache_{chunk_size, coordinate_limit, maximum_chunks};

    std::vector<kinetra::Body> generate(Coordinate coordinate) const;
};

}
