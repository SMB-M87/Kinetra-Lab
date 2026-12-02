#pragma once

#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/selection.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/terrain.h"

#include <kinetra/simulation/math.h>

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
/// on its first activation while it stays resident. Body ids change when the store is
/// rebuilt: evict() applies the store's remap. A value type: a copy is an independent
/// population.
class Population {
  public:
    /// Largest population; populate_chunks() spawns no agent beyond it.
    static constexpr std::size_t maximum_agents = 1200;

    /// The agents, in the order they were added.
    std::span<const Agent> agents() const { return agents_; }
    /// The agents, to steer, command or replan them.
    std::span<Agent> agents() { return agents_; }
    /// The chunks that spawned agents while they stayed resident.
    const std::set<Terrain::Coordinate> &populated() const { return populated_; }

    /// Terrain's start: spawns `count` agents at points drawn from `seed` in the 72 by 48
    /// unit region around the player's start at (0, -18), clear of the seed's terrain, of
    /// the bodies in `bodies` and of the spot reserved for the player and the props, and
    /// adds their bodies to `bodies`. With any agent, the twelve chunks around the start
    /// count as populated. Throws std::runtime_error when an agent finds no free point in
    /// 1000 attempts.
    void populate_initial(int count, std::uint32_t seed, BodyStore &bodies);
    /// Spawns up to 12 agents in 160 attempts, drawn from the chunk's coordinate and
    /// `terrain`'s seed, in each chunk of `terrain` that overlaps `active_view` and was not
    /// populated, until the population reaches maximum_agents. New agents start dormant.
    /// `terrain_dropped` says whether `bodies` already holds only its movers; otherwise the
    /// first spawn drops the terrain first, so the new agents' bodies follow the movers.
    /// Returns whether a chunk was populated; then `bodies` holds only movers.
    bool populate_chunks(kinetra::Aabb active_view, const Terrain &terrain, BodyStore &bodies,
                         bool terrain_dropped);
    /// Forgets the populated chunks that no longer overlap `retained`, so a chunk that comes
    /// back is populated afresh.
    void forget_chunks(kinetra::Aabb retained);

    /// Adds an agent on body `body`, with its home at `home` and its random sequence from
    /// `seed`, for an authored layout that builds its bodies itself. It starts dormant:
    /// wake() wakes it.
    void add(std::size_t body, kinetra::Vec2 home, std::uint32_t seed) {
        agents_.emplace_back(body, home, seed);
    }
    /// Replaces the agents with new awake ones on the moving bodies `ids` of `bodies`, each
    /// with its home at its body's position and its random sequence from `seed`, ending the
    /// old agents' plans in `passing` first. Throws std::invalid_argument, before changing
    /// anything, when an id is not a moving body, is the player or repeats.
    void place(std::span<const std::size_t> ids, std::uint32_t seed, const BodyStore &bodies,
               PassingAdapter &passing);
    /// Removes the agents whose body `discard` marks, forgetting the selection in
    /// `selection` when it holds one of them, and moves the others to their new body ids
    /// in `remap` (BodyStore::remove()).
    void evict(const std::vector<bool> &discard, std::span<const std::size_t> remap, Selection &selection);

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

  private:
    std::vector<Agent> agents_;
    std::set<Terrain::Coordinate> populated_;

    /// Spawns an agent at `position` with its random sequence from `seed`, unless the point
    /// lies in the spot reserved for the player and the props, within 1.5 units of a body of
    /// `bodies`, or its body would overlap an obstacle of `chunks`. Returns whether it did.
    bool spawn(kinetra::Vec2 position, const Terrain::Chunks &chunks, BodyStore &bodies, std::uint32_t seed);
};
} // namespace demo
