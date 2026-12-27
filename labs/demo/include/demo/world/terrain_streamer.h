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

class TerrainStreamer;

struct BodySweep {
    const TerrainStreamer *terrain{};
    const kinetra::ContactSettings *contact{};
    float radius{}, core{};
    bool operator()(kinetra::Vec2 from, kinetra::Vec2 to) const;
};

class TerrainStreamer {
  public:
    explicit TerrainStreamer(std::uint32_t seed, float length_scale = 1)
        : terrain_(seed), preview_(seed), navigation_(length_scale, 0.85f * length_scale),
          resolution_(length_scale), index_(4 * length_scale) {}

    const Terrain &terrain() const { return terrain_; }
    const Terrain &preview() const { return preview_; }
    const kinetra::Navigation &navigation() const { return navigation_; }
    kinetra::Aabb navigation_area() const { return navigation_area_; }
    std::uint64_t navigation_revision() const { return navigation_revision_; }
    kinetra::CorridorGrid corridor_grid() const {
        return {navigation_area_.min - kinetra::Vec2{resolution_, resolution_} * 0.5f,
                {resolution_, resolution_}};
    }
    Terrain::Coordinate origin_chunk() const { return origin_; }
    kinetra::Vec2 origin() const { return terrain_.area(origin_).min; }
    kinetra::Body local(kinetra::Body body) const;
    bool blocked(const kinetra::Body &body) const;
    std::span<const kinetra::Body> loaded() const { return loaded_; }
    std::span<const kinetra::BodyHandle> handles() const { return handles_; }
    bool loads(Terrain::Coordinate chunk, std::size_t body) const;
    std::vector<kinetra::Body> unloaded(kinetra::Aabb area) const;
    bool way_clear(float radius, kinetra::Vec2 from, kinetra::Vec2 to,
                   const kinetra::ContactSettings &contact) const;
    bool way_clear(float radius, float core, kinetra::Vec2 from, kinetra::Vec2 to,
                   const kinetra::ContactSettings &contact) const;
    BodySweep body_clear(const kinetra::Body &body, const kinetra::ContactSettings &contact) const;
    std::vector<std::size_t> loaded_near(kinetra::Aabb area) const { return index_.query(area); }

    void sample_preview(kinetra::Aabb view) { preview_.update(world(view), 0); }
    bool update(kinetra::Aabb retained) { return terrain_.update(world(retained), 0); }
    void load(kinetra::Aabb retained, kinetra::Aabb active_view, BodyStore &bodies);
    void arrange(std::vector<kinetra::Body> obstacles, kinetra::Aabb navigation_area);
    void place(BodyStore &bodies);
    void insert(std::size_t index, const kinetra::Body &body, BodyStore &bodies);
    void remove(std::size_t index, BodyStore &bodies);
    void rebuild_navigation();
    void set_origin(Terrain::Coordinate origin) { origin_ = origin; }
    void rebase(Terrain::Coordinate origin, BodyStore &bodies);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    using Source = std::pair<Terrain::Coordinate, std::size_t>;

    Terrain terrain_;
    Terrain preview_;
    Terrain::Coordinate origin_{};
    kinetra::Navigation navigation_;
    float resolution_;
    kinetra::Aabb navigation_area_{};
    std::uint64_t navigation_revision_{};
    std::vector<kinetra::Body> loaded_;
    kinetra::SpatialGrid index_;
    std::vector<std::optional<Source>> sources_;
    std::vector<kinetra::BodyHandle> handles_;
    std::vector<kinetra::BodyHandle> dropped_;

    kinetra::Aabb world(kinetra::Aabb area) const;
    void index_loaded();
};
}
