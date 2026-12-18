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

/// The agents of a simulation and where they spawn: the seeded population around the player's
/// start, the agents each newly active chunk adds once, and the agents of an authored or a
/// hand-built layout. Each agent drives a moving body of a BodyStore other than the player.
/// Distances are world units.
///
/// The population remembers which terrain chunks it populated, so a chunk spawns agents only
/// on its first activation while it stays resident. Every agent names its body by its
/// handle, which no other body's removal changes; evict() drops the agents whose body the
/// store no longer holds. Chunks, the terrain and the spot reserved at the player's start are
/// in world coordinates; bodies, homes, goals and areas in the simulation's, world
/// coordinates minus `origin` where a function takes it (Simulation::origin()). A value
/// type: a copy is an independent population.
class Population {
  public:
    /// Largest population; populate_chunks() spawns no agent beyond it.
    static constexpr std::size_t maximum_agents = 1200;

    /// A population whose agents scale their own lengths by `length_scale` (Agent).
    explicit Population(float length_scale = 1) : length_scale_(length_scale) {}

    /// The agents, in the order they were added.
    std::span<const Agent> agents() const { return agents_; }
    /// The agents, to steer, command or replan them.
    std::span<Agent> agents() { return agents_; }
    /// The chunks that spawned agents while they stayed resident.
    const std::set<Terrain::Coordinate> &populated() const { return populated_; }

    /// Terrain's start: spawns `count` agents at points drawn from `seed` in the 72 by 48
    /// unit region around the player's start at (0, -18), clear of the seed's terrain, of
    /// the movers in `bodies` and of the spot reserved for the player and the props, and
    /// adds their bodies to `bodies` as movers. With any agent, the twelve chunks around the start
    /// count as populated. Throws std::runtime_error when an agent finds no free point in
    /// 1000 attempts.
    void populate_initial(int count, std::uint32_t seed, BodyStore &bodies);
    /// Spawns up to 12 agents in 160 attempts, drawn from the chunk's coordinate and
    /// `terrain`'s seed, in each chunk of `terrain` that overlaps `active_view` and was not
    /// populated, until the population reaches maximum_agents. New agents start dormant;
    /// their bodies join `bodies` as movers. Returns whether a chunk was populated. A spawn
    /// point is drawn and checked in world coordinates, and its agent placed at it minus
    /// `origin`, as `active_view` is.
    bool populate_chunks(kinetra::Aabb active_view, const Terrain &terrain, BodyStore &bodies,
                         kinetra::Vec2 origin = {});
    /// Forgets the populated chunks that no longer overlap `retained`, so a chunk that comes
    /// back is populated afresh. `retained` is relative to `origin`.
    void forget_chunks(kinetra::Aabb retained, kinetra::Vec2 origin = {});

    /// Adds an agent on the mover at index `mover` of `bodies`, with its home at `home` and
    /// its random sequence from `seed`, for an authored layout that builds its bodies itself.
    /// It starts dormant: wake() wakes it.
    void add(std::size_t mover, kinetra::Vec2 home, std::uint32_t seed, const BodyStore &bodies) {
        agents_.emplace_back(bodies.movers()[mover], mover, home, seed);
    }
    /// Replaces the agents with new awake ones on the movers `movers` of `bodies`, each with
    /// its home at its body's position and its random sequence from `seed`, ending the old
    /// agents' plans in `passing` first. Throws std::invalid_argument, before changing
    /// anything, when a handle names no mover, names the player or repeats.
    void place(std::span<const kinetra::BodyHandle> movers, std::uint32_t seed, const BodyStore &bodies,
               PassingAdapter &passing);
    /// Removes the agents whose body `bodies` no longer holds, after BodyStore::evict(),
    /// forgetting the selection in `selection` when it holds one of them.
    void evict(const BodyStore &bodies, Selection &selection);
    /// Moves every agent to the new body at the mover index its body had: `movers` holds that
    /// index per agent, and `bodies` was arranged since (Simulation::arrange()).
    void rebind(std::span<const std::size_t> movers, const BodyStore &bodies);

    /// Commands agent `index` to `destination`. An awake agent first ends its plan in
    /// `passing`, and `showcase` leaves it to the command until it holds there; a dormant
    /// agent ignores the command. Throws std::out_of_range for an index beyond agents().
    void command(std::size_t index, kinetra::Vec2 destination, PassingAdapter &passing,
                 ShowcaseRunner &showcase);
    /// Commands every agent to `destination`, as command() does.
    void command_all(kinetra::Vec2 destination, PassingAdapter &passing, ShowcaseRunner &showcase);

    /// Wakes the agents whose body in `bodies` lies in `area` and puts the others to sleep
    /// (Agent::update_visibility()).
    void wake(kinetra::Aabb area, const BodyStore &bodies);
    /// Makes every agent plan its route again, after the terrain or the navigation changed.
    void invalidate_routes();
    /// Moves every point the agents hold by `offset` (Agent::translate()), for a simulation
    /// whose origin moved.
    void translate(kinetra::Vec2 offset) {
        for (auto &agent : agents_)
            agent.translate(offset);
    }

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    float length_scale_;
    std::vector<Agent> agents_;
    std::set<Terrain::Coordinate> populated_;

    /// Spawns an agent at world point `position` with its random sequence from `seed`,
    /// unless the point lies in the spot reserved for the player and the props, within 1.5
    /// units of a body of `bodies`, or its body would overlap an obstacle of `chunks`; its
    /// body and home lie at `position` minus `origin`. Returns whether it did.
    bool spawn(kinetra::Vec2 position, const Terrain::Chunks &chunks, BodyStore &bodies, std::uint32_t seed,
               kinetra::Vec2 origin = {});
};
} // namespace demo
