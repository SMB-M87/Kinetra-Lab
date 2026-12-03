#pragma once

#include "demo/world/body_store.h"
#include "demo/world/terrain.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace demo {

/// The terrain of a simulation and the routes over it: the seeded chunks around the player, the
/// terrain bodies loaded into the world with an index of their bounds and their handles, the
/// navigation over the area around the player's view, and a preview of the terrain around a
/// ghost camera for drawing. Authored layouts arrange() fixed obstacles instead.
///
/// The streamer keeps the world's terrain in step with loaded() by removal and insertion
/// (place()): a body it loads again keeps its handle, one it no longer loads leaves the world,
/// and a new one is inserted. A chunk's body is the same body as long as the chunk stays
/// resident, since a seed and a coordinate determine the chunk. Distances are world units. A
/// value type: a copy is an independent streamer, which holds the handles of the terrain in
/// a copy of its store.
class TerrainStreamer {
  public:
    /// Terrain from `seed`; nothing is loaded until update() and load().
    /// A streamer whose navigation has a resolution of 1 unit and a radius of 0.85, and whose
    /// index a cell of 4, each times `length_scale`, the simulation's; the generated terrain
    /// is not scaled.
    explicit TerrainStreamer(std::uint32_t seed, float length_scale = 1)
        : terrain_(seed), preview_(seed), navigation_(length_scale, 0.85f * length_scale),
          index_(4 * length_scale) {}

    /// The terrain chunks that physics uses, around the player.
    const Terrain &terrain() const { return terrain_; }
    /// Terrain sampled around a ghost camera, for drawing only.
    const Terrain &preview() const { return preview_; }
    /// The route planner over the area around the player's active view.
    const kinetra::Navigation &navigation() const { return navigation_; }
    /// The terrain bodies that load() or arrange() last loaded, in chunk order: by chunk
    /// coordinate, then in their chunk's order; an arranged layout in its own order. The
    /// world holds them in an order of its own.
    std::span<const kinetra::Body> loaded() const { return loaded_; }
    /// The world handle of each body of loaded(), at the same index; a default handle for a
    /// body that place() has not put into the world yet.
    std::span<const kinetra::BodyHandle> handles() const { return handles_; }
    /// Indices into loaded() of the bodies whose bounds may overlap `area`.
    std::vector<std::size_t> loaded_near(kinetra::Aabb area) const { return index_.query(area); }

    /// Samples the preview around `view`.
    void sample_preview(kinetra::Aabb view) { preview_.update(view, 0); }
    /// Keeps the chunks that overlap `retained` and generates the missing ones. Returns
    /// whether a chunk was added or removed. Throws what Terrain::update() throws.
    bool update(kinetra::Aabb retained) { return terrain_.update(retained, 0); }
    /// Loads the chunks' bodies within `retained` and puts them into `bodies` (place()).
    /// Rebuilds the index and the navigation around `active_view` plus a margin for wander
    /// goals. The caller invalidates every route.
    void load(kinetra::Aabb retained, kinetra::Aabb active_view, BodyStore &bodies);
    /// Makes `obstacles` the loaded terrain, with the navigation over `navigation_area`.
    /// Throws what Navigation::rebuild throws for an invalid area, before changing anything.
    /// The obstacles enter the world at the next place(), which removes the terrain loaded
    /// before.
    void arrange(std::vector<kinetra::Body> obstacles, kinetra::Aabb navigation_area);
    /// Brings the terrain of `bodies` in step with loaded(): removes, in the order they were
    /// loaded, the bodies placed before that are no longer loaded and that `bodies` still
    /// holds, then inserts, in loaded() order, the loaded bodies not placed yet.
    void place(BodyStore &bodies);

  private:
    /// A loaded chunk body: its chunk and its index there.
    using Source = std::pair<Terrain::Coordinate, std::size_t>;

    Terrain terrain_;
    Terrain preview_;
    kinetra::Navigation navigation_;
    /// The loaded terrain bodies, and an index of their bounds: index i is loaded_[i].
    std::vector<kinetra::Body> loaded_;
    kinetra::SpatialGrid index_;
    /// Per loaded body: where in the chunks it comes from, none for an arranged obstacle,
    /// and its handle (handles()).
    std::vector<std::optional<Source>> sources_;
    std::vector<kinetra::BodyHandle> handles_;
    /// The handles of bodies placed before and no longer loaded, which place() removes.
    std::vector<kinetra::BodyHandle> dropped_;
};
} // namespace demo
