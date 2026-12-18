#pragma once

#include "demo/world/body_store.h"
#include "demo/world/terrain.h"

#include <kinetra/simulation/navigation.h>
#include <kinetra/simulation/path_smoothing.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/state_text.h>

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
///
/// **Two frames.** The chunks, the preview and every coordinate of terrain() and preview()
/// are in world coordinates, which seed and place the terrain. Everything else the streamer
/// takes and gives (the areas, loaded(), the navigation, the bodies it puts into the world)
/// is in the simulation's coordinates: world coordinates minus origin(), the corner of a
/// chunk. A chunk's body enters the simulation as local() of it, its world position minus
/// that corner, which does not round for a body near the origin. The origin is the world's
/// until the simulation moves it (set_origin(), rebase()).
class TerrainStreamer {
  public:
    /// Terrain from `seed`; nothing is loaded until update() and load().
    /// A streamer whose navigation has a resolution of 1 unit and a radius of 0.85, and whose
    /// index a cell of 4, each times `length_scale`, the simulation's; the generated terrain
    /// is not scaled.
    explicit TerrainStreamer(std::uint32_t seed, float length_scale = 1)
        : terrain_(seed), preview_(seed), navigation_(length_scale, 0.85f * length_scale),
          resolution_(length_scale), index_(4 * length_scale) {}

    /// The terrain chunks that physics uses, around the player.
    const Terrain &terrain() const { return terrain_; }
    /// Terrain sampled around a ghost camera, for drawing only.
    const Terrain &preview() const { return preview_; }
    /// The route planner over the area around the player's active view.
    const kinetra::Navigation &navigation() const { return navigation_; }
    /// The corridor raster of navigation() for kinetra::smooth_path()'s funnel: a cell of the
    /// navigation's resolution around each of its grid points, the corner of the first half a
    /// resolution before the area it was last rebuilt for (#247).
    /// The area navigation() was last rebuilt for.
    kinetra::Aabb navigation_area() const { return navigation_area_; }
    /// Counts the rebuilds of navigation(): equal values mean the same navigation, so a
    /// result computed from it, as a flow field, can be kept until it changes.
    std::uint64_t navigation_revision() const { return navigation_revision_; }
    kinetra::CorridorGrid corridor_grid() const {
        return {navigation_area_.min - kinetra::Vec2{resolution_, resolution_} * 0.5f,
                {resolution_, resolution_}};
    }
    /// The chunk whose corner is the simulation's origin.
    Terrain::Coordinate origin_chunk() const { return origin_; }
    /// The corner of origin_chunk() in world coordinates: the simulation's origin.
    kinetra::Vec2 origin() const { return terrain_.area(origin_).min; }
    /// `body`, a body of terrain() or preview(), in the simulation's coordinates.
    kinetra::Body local(kinetra::Body body) const;
    /// Whether `body`, in the simulation's coordinates, overlaps generated terrain, loaded or
    /// not (Terrain::blocked() at its world position).
    bool blocked(const kinetra::Body &body) const;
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
    void sample_preview(kinetra::Aabb view) { preview_.update(world(view), 0); }
    /// Keeps the chunks that overlap `retained` and generates the missing ones. Returns
    /// whether a chunk was added or removed. Throws what Terrain::update() throws.
    bool update(kinetra::Aabb retained) { return terrain_.update(world(retained), 0); }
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
    /// Makes the corner of `origin` the simulation's origin without moving anything, for an
    /// arrangement that is laid out relative to it (Simulation::arrange()).
    void set_origin(Terrain::Coordinate origin) { origin_ = origin; }
    /// Moves the simulation's origin to the corner of `origin`: every loaded chunk body,
    /// here and in `bodies`, becomes local() of its chunk's body again, and an arranged
    /// obstacle moves by the difference of the two corners. The index follows; the navigation
    /// is the caller's to rebuild (load()), since it covers an area of the caller's.
    void rebase(Terrain::Coordinate origin, BodyStore &bodies);

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules, the seed and length scale. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    /// A loaded chunk body: its chunk and its index there.
    using Source = std::pair<Terrain::Coordinate, std::size_t>;

    Terrain terrain_;
    Terrain preview_;
    /// The chunk whose corner is the simulation's origin.
    Terrain::Coordinate origin_{};
    kinetra::Navigation navigation_;
    /// The navigation's resolution, and the area it was last rebuilt for.
    float resolution_;
    kinetra::Aabb navigation_area_{};
    std::uint64_t navigation_revision_{};
    /// The loaded terrain bodies, and an index of their bounds: index i is loaded_[i].
    std::vector<kinetra::Body> loaded_;
    kinetra::SpatialGrid index_;
    /// Per loaded body: where in the chunks it comes from, none for an arranged obstacle,
    /// and its handle (handles()).
    std::vector<std::optional<Source>> sources_;
    std::vector<kinetra::BodyHandle> handles_;
    /// The handles of bodies placed before and no longer loaded, which place() removes.
    std::vector<kinetra::BodyHandle> dropped_;

    /// `area`, in the simulation's coordinates, in world coordinates; unchanged at the
    /// world's origin.
    kinetra::Aabb world(kinetra::Aabb area) const;
    /// Rebuilds index_ from loaded_.
    void index_loaded();
};
} // namespace demo
