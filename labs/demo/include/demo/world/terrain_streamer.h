#pragma once

#include "demo/world/body_store.h"
#include "demo/world/terrain.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/spatial_grid.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace demo {

/// The terrain of a simulation and the routes over it: the seeded chunks around the player, the
/// terrain bodies loaded into the world with an index of their bounds, the navigation over
/// the area around the player's view, and a preview of the terrain around a ghost camera
/// for drawing. Authored layouts arrange() fixed obstacles instead. Distances are world
/// units. A value type: a copy is an independent streamer.
class TerrainStreamer {
  public:
    /// Terrain from `seed`; nothing is loaded until update() and load().
    explicit TerrainStreamer(std::uint32_t seed) : terrain_(seed), preview_(seed) {}

    /// The terrain chunks that physics uses, around the player.
    const Terrain &terrain() const { return terrain_; }
    /// Terrain sampled around a ghost camera, for drawing only.
    const Terrain &preview() const { return preview_; }
    /// The route planner over the area around the player's active view.
    const kinetra::Navigation &navigation() const { return navigation_; }
    /// The terrain bodies that load() or arrange() last put into the world, in their order
    /// there.
    std::span<const kinetra::Body> loaded() const { return loaded_; }
    /// Indices into loaded() of the bodies whose bounds may overlap `area`.
    std::vector<std::size_t> loaded_near(kinetra::Aabb area) const { return index_.query(area); }

    /// Samples the preview around `view`.
    void sample_preview(kinetra::Aabb view) { preview_.update(view, 0); }
    /// Keeps the chunks that overlap `retained` and generates the missing ones. Returns
    /// whether a chunk was added or removed. Throws what Terrain::update() throws.
    bool update(kinetra::Aabb retained) { return terrain_.update(retained, 0); }
    /// Loads the chunks' bodies within `retained` into `bodies`, which hold only movers:
    /// they become its terrain. Rebuilds the index and the navigation around `active_view`
    /// plus a margin for wander goals. The caller invalidates every route.
    void load(kinetra::Aabb retained, kinetra::Aabb active_view, BodyStore &bodies);
    /// Makes `obstacles` the loaded terrain, with the navigation over `navigation_area`.
    /// Throws what Navigation::rebuild throws for an invalid area, before changing anything.
    /// The caller puts the obstacles into the world.
    void arrange(std::vector<kinetra::Body> obstacles, kinetra::Aabb navigation_area);

  private:
    Terrain terrain_;
    Terrain preview_;
    kinetra::Navigation navigation_;
    /// The loaded terrain bodies, and an index of their bounds: index i is loaded_[i].
    std::vector<kinetra::Body> loaded_;
    kinetra::SpatialGrid index_{4};
};
} // namespace demo
