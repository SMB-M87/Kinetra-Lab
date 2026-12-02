#pragma once

#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

/// The bodies of a Demo simulation, in one kinetra::World: the moving bodies first, then the
/// loaded terrain. Body ids below moving_count() are movers (agents, the player and the
/// props); the terrain follows them.
///
/// The world cannot remove a body, so every change of the movers rebuilds it: keep_only()
/// and remove() leave only movers, add() appends new ones, and load_terrain() makes every
/// body so far a mover and appends the terrain. Between keep_only() or remove() and the
/// next load_terrain(), moving_count() counts the movers that stayed, not the ones add()
/// appended. remove() renumbers the movers after a removed one and returns the remap, which
/// every holder of a body id applies; the store remaps the player itself. Stable handles
/// replace the rebuild in a later step, with a new recording
/// (https://github.com/SMB-M87/Kinetra-Lab/wiki/2026-11-30-refactor-program#demo).
/// Distances are world units, times seconds. A value type: a copy is an independent store.
class BodyStore {
  public:
    /// The physics world: the moving bodies first, then the loaded terrain.
    const kinetra::World &world() const { return world_; }
    /// Number of moving bodies, which occupy body ids 0 up to this count.
    std::size_t moving_count() const { return moving_count_; }
    /// Body id of the player, a mover.
    std::size_t player() const { return player_; }
    /// The moving bodies, in id order. Valid until the store changes.
    std::span<const kinetra::Body> movers() const { return world_.bodies().first(moving_count_); }

    /// Body `id`, a mover or terrain. The reference is valid until the store changes its
    /// bodies.
    kinetra::Body &body(std::size_t id) { return world_.body(id); }
    /// Read-only body `id`, a mover or terrain.
    const kinetra::Body &body(std::size_t id) const { return world_.body(id); }
    /// Mover `id`. Throws std::out_of_range for an id at or above moving_count(), which
    /// names terrain.
    kinetra::Body &moving_body(std::size_t id);

    /// Appends `body` and returns its id; it becomes a mover at the next load_terrain(), so
    /// call it only while the world holds no terrain.
    std::size_t add(const kinetra::Body &body) { return world_.add(body); }
    /// Makes mover `id` the player.
    void set_player(std::size_t id) { player_ = id; }
    /// Sets the world's gravity in world units per second squared; rebuilds keep it.
    void set_gravity(kinetra::Vec2 gravity) { world_.gravity = gravity; }
    /// Advances the physics by `dt` seconds.
    void step(float dt) { world_.step(dt); }

    /// Replaces the world's bodies with `movers`, dropping the terrain. `movers` must not
    /// view this store's own bodies.
    void keep_only(std::span<const kinetra::Body> movers);
    /// Every body the world holds now becomes a mover, and `terrain` follows them.
    void load_terrain(std::span<const kinetra::Body> terrain);
    /// Removes the movers marked in `discard` (one entry per mover; never the player) and
    /// the terrain, keeping the order of the rest. Returns the new id of every old mover id;
    /// entries of removed movers are unspecified. Remaps the player.
    std::vector<std::size_t> remove(const std::vector<bool> &discard);
    /// Replaces every body: `movers` become ids 0 to `movers.size()`, `player` one of them,
    /// and `terrain` follows. The caller checks that `player` is a mover.
    void arrange(std::span<const kinetra::Body> movers, std::size_t player,
                 std::span<const kinetra::Body> terrain);

  private:
    kinetra::World world_;
    std::size_t moving_count_{};
    std::size_t player_{};
};
} // namespace demo
