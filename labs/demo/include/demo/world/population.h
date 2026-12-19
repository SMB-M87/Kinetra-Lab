#pragma once

#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/selection.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/terrain.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <vector>

namespace demo {

class Population {
  public:
    static constexpr std::size_t maximum_agents = 1200;

    explicit Population(float length_scale = 1) : length_scale_(length_scale) {}

    std::span<const Agent> agents() const { return agents_; }
    std::span<Agent> agents() { return agents_; }
    const std::set<Terrain::Coordinate> &populated() const { return populated_; }

    void populate_initial(int count, std::uint32_t seed, BodyStore &bodies);
    bool populate_chunks(kinetra::Aabb active_view, const Terrain &terrain, BodyStore &bodies,
                         kinetra::Vec2 origin = {});
    void forget_chunks(kinetra::Aabb retained, kinetra::Vec2 origin = {});

    void add(std::size_t mover, kinetra::Vec2 home, std::uint32_t seed, const BodyStore &bodies) {
        agents_.emplace_back(bodies.movers()[mover], mover, home, seed);
    }
    void place(std::span<const kinetra::BodyHandle> movers, std::uint32_t seed, const BodyStore &bodies,
               PassingAdapter &passing);
    void evict(const BodyStore &bodies, Selection &selection);
    void rebind(std::span<const std::size_t> movers, const BodyStore &bodies);

    void command(std::size_t index, kinetra::Vec2 destination, PassingAdapter &passing,
                 ShowcaseRunner &showcase);
    void command_all(kinetra::Vec2 destination, PassingAdapter &passing, ShowcaseRunner &showcase);

    void wake(kinetra::Aabb area, const BodyStore &bodies);
    void invalidate_routes();
    void translate(kinetra::Vec2 offset) {
        for (auto &agent : agents_)
            agent.translate(offset);
    }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    float length_scale_;
    std::vector<Agent> agents_;
    std::set<Terrain::Coordinate> populated_;

    bool spawn(kinetra::Vec2 position, const Terrain::Chunks &chunks, BodyStore &bodies, std::uint32_t seed,
               kinetra::Vec2 origin = {});
};
}
