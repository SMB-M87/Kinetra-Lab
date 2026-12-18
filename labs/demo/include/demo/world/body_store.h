#pragma once

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

/// The bodies of a Demo simulation, in one kinetra::World, named by its stable
/// kinetra::BodyHandle: the movers (agents, the player and the props) and the loaded terrain.
///
/// The store keeps the movers' handles in mover order, the order they were added in, which
/// a removal keeps for the others: a mover's index in movers() is its **mover index**, which
/// the tick's snapshot, passing and avoidance number the movers by. A body's index in the
/// world is something else: add_mover() and insert_terrain() append, and every removal
/// (evict(), remove_terrain()) is the world's swap-remove, which moves the world's last body,
/// a mover or terrain, into the removed one's index. That order is the order physics visits
/// the bodies in, so it decides the results of later steps; it follows only from the order of
/// the calls. No handle changes but a removed body's, so no holder of a handle needs a remap.
/// Whether a body sleeps is the world's flag, which moves with the body; the tick sets it
/// from its agent's activity (NavigateAgents), and an added body is awake.
/// Distances are world units, times seconds. A value type: a copy is an independent store,
/// and the handles name the same bodies in both.
class BodyStore {
  public:
    /// A store whose world has a broad-phase cell of 4 units and Kinetra's contact slop and
    /// bounce speed, each times `length_scale`, the simulation's, and contact rounding guards
    /// relative to each pair's magnitudes (kinetra::ToleranceMode::relative).
    explicit BodyStore(float length_scale = 1);
    /// The physics world: the movers and the loaded terrain, in the order physics visits them.
    const kinetra::World &world() const { return world_; }
    /// The movers' handles in mover order. Valid until the movers change.
    std::span<const kinetra::BodyHandle> movers() const { return movers_; }
    /// Number of movers.
    std::size_t moving_count() const { return movers_.size(); }
    /// Handle of the player, a mover.
    kinetra::BodyHandle player() const { return player_; }
    /// Whether `body` names a mover of this store.
    bool moves(kinetra::BodyHandle body) const noexcept;
    /// Index in movers() of mover `body`. Throws std::out_of_range for a handle that names
    /// no mover: terrain, or no body. Valid until the movers change.
    std::size_t mover_index(kinetra::BodyHandle body) const;

    /// Body `body`, a mover or terrain. Throws std::out_of_range when it names no body. The
    /// reference is valid until the store changes its bodies.
    kinetra::Body &body(kinetra::BodyHandle body) { return world_.body(body); }
    /// Read-only body `body`, a mover or terrain.
    const kinetra::Body &body(kinetra::BodyHandle body) const { return world_.body(body); }
    /// Mover `body`. Throws std::out_of_range for a handle that names no mover.
    kinetra::Body &moving_body(kinetra::BodyHandle body);

    /// Appends `body` to the world and to the movers; returns its handle.
    kinetra::BodyHandle add_mover(const kinetra::Body &body);
    /// Makes mover `body` the player. Throws std::invalid_argument for a handle that names
    /// no mover.
    void set_player(kinetra::BodyHandle body);
    /// Removes the movers `evicted`, never the player, from the world one by one in the
    /// given order, and from movers(), which keeps the order of the others. Throws
    /// std::invalid_argument, before changing anything, for a handle that names no mover,
    /// names the player or repeats.
    void evict(std::span<const kinetra::BodyHandle> evicted);
    /// Appends terrain `body` to the world; returns its handle.
    kinetra::BodyHandle insert_terrain(const kinetra::Body &body) { return world_.insert(body); }
    /// Removes terrain `body` from the world. Throws std::invalid_argument for a mover and
    /// std::out_of_range when it names no body, before changing anything.
    void remove_terrain(kinetra::BodyHandle body);
    /// Replaces every body: `movers` become the movers in this order, the one at index
    /// `player` the player; the world holds nothing else. Every earlier handle names no body
    /// from then on. Throws std::invalid_argument, before changing anything, when `player`
    /// is not an index into `movers`.
    void arrange(std::span<const kinetra::Body> movers, std::size_t player);

    /// Puts body `body` to sleep in the world (kinetra::World::sleep): step() takes it as a
    /// fixed body and leaves every field of it as it was. Throws std::out_of_range when it
    /// names no body.
    void sleep(kinetra::BodyHandle body) { world_.sleep(body); }
    /// Wakes body `body` (kinetra::World::wake): step() moves it again from its stored state.
    /// Throws std::out_of_range when it names no body.
    void wake(kinetra::BodyHandle body) { world_.wake(body); }

    /// Moves every mover by `offset`, for a simulation whose origin moved; the terrain is its
    /// streamer's to move (TerrainStreamer::rebase()). A zero component of `offset` changes
    /// nothing on its axis.
    void translate_movers(kinetra::Vec2 offset);
    /// Sets the world's gravity in world units per second squared.
    void set_gravity(kinetra::Vec2 gravity) { world_.gravity = gravity; }
    /// Sets whether the world sweeps turning boxes and polygons (kinetra::World::rotational_sweep).
    void set_rotational_sweep(kinetra::RotationalSweep sweep) { world_.rotational_sweep = sweep; }
    /// Advances the physics by `dt` seconds.
    void step(float dt) { world_.step(dt); }

    /// Writes what changes while it runs to `out`, as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::World world_;
    std::vector<kinetra::BodyHandle> movers_;
    /// Per handle slot: the mover index of the mover in that slot; stale for a slot that
    /// holds no mover, which moves() tells by comparing the handle in movers_.
    std::vector<std::size_t> mover_of_slot_;
    kinetra::BodyHandle player_{};

    /// Sets mover_of_slot_ for the movers from index `first` on.
    void index_movers(std::size_t first);
};
} // namespace demo
