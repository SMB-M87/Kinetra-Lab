#pragma once

#include <kinetra/simulation/chunk_cache.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace demo {

/// Camera-driven, disposable obstacle chunks. A seed and chunk coordinate fully
/// determine terrain; no visited-area history or SDL state is retained.
///
/// Each chunk is a square of chunk_size world units holding up to 9 fixed circles and
/// rotated boxes, none overlapping another of the same chunk. The area around the
/// player's start (x within ±32, y within ±19) stays free. Which chunks are resident is
/// Kinetra's kinetra::ChunkCache; the Demo adds only what a chunk holds. A value type:
/// copies share nothing.
class Terrain {
  public:
    /// Side of a chunk in world units.
    static constexpr float chunk_size = 32;
    /// Largest absolute world coordinate a view or a queried body may reach.
    static constexpr float coordinate_limit = 200000;
    /// Most chunks one update() may load, which bounds memory for a far-out zoom.
    static constexpr int maximum_chunks = 4096;
    /// Chunk index: world x and y divided by chunk_size, rounded down.
    using Coordinate = kinetra::ChunkCoordinate;
    /// The loaded chunks and their fixed obstacles, ordered by coordinate: by x, then y.
    using Chunks = kinetra::ChunkCache<std::vector<kinetra::Body>>::Chunks;

    /// Terrain generated from `seed`; no chunk is loaded until update().
    explicit Terrain(std::uint32_t seed) : seed_(seed) {}
    /// The chunks the last update() loaded.
    const Chunks &chunks() const { return cache_.chunks(); }
    /// The world area of chunk `coordinate`: chunk_size units square from its corner.
    kinetra::Aabb area(Coordinate coordinate) const { return cache_.area(coordinate); }
    /// The chunk that holds `point` (kinetra::ChunkCache::chunk_of()). Throws
    /// std::invalid_argument for a nonfinite point or a chunk beyond the range of int.
    Coordinate chunk_of(kinetra::Vec2 point) const { return cache_.chunk_of(point); }
    /// The seed every chunk is generated from.
    std::uint32_t seed() const { return seed_; }

    /// Whether `body` overlaps generated terrain, loaded or not, so a distant ghost
    /// destination can be checked without becoming resident. A body outside
    /// coordinate_limit or with non-finite bounds counts as blocked.
    bool blocked(const kinetra::Body &body) const;

    /// Load the chunks that `view` touches plus `margin` chunks around them; evict all
    /// others. Returns whether a chunk was loaded or evicted, so physics needs new
    /// obstacles. Throws std::invalid_argument, before changing anything, for a
    /// non-finite or unordered view, one beyond coordinate_limit, one that needs more
    /// than maximum_chunks, or a negative margin (kinetra::ChunkCache::update()); negative
    /// coordinates are fine.
    bool update(kinetra::Aabb view, int margin = 1);

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules, the seed. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    std::uint32_t seed_;
    kinetra::ChunkCache<std::vector<kinetra::Body>> cache_{chunk_size, coordinate_limit, maximum_chunks};
    /// The view and margin of the last update(), which made the resident chunks exactly those
    /// of its range: a restore updates to it again, and the chunks come back as they were.
    std::optional<std::pair<kinetra::Aabb, int>> view_;

    /// Seed each chunk separately so exploration order cannot affect generation.
    /// Keep shapes inside their chunk and preserve an obstacle-free spawn clearing.
    std::vector<kinetra::Body> generate(Coordinate coordinate) const;
};

} // namespace demo
