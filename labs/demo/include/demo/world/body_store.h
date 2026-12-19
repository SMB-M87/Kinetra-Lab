#pragma once

#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

class BodyStore {
  public:
    explicit BodyStore(float length_scale = 1);
    const kinetra::World &world() const { return world_; }
    std::span<const kinetra::BodyHandle> movers() const { return movers_; }
    std::size_t moving_count() const { return movers_.size(); }
    kinetra::BodyHandle player() const { return player_; }
    bool moves(kinetra::BodyHandle body) const noexcept;
    std::size_t mover_index(kinetra::BodyHandle body) const;

    kinetra::Body &body(kinetra::BodyHandle body) { return world_.body(body); }
    const kinetra::Body &body(kinetra::BodyHandle body) const { return world_.body(body); }
    kinetra::Body &moving_body(kinetra::BodyHandle body);

    kinetra::BodyHandle add_mover(const kinetra::Body &body);
    void set_player(kinetra::BodyHandle body);
    void evict(std::span<const kinetra::BodyHandle> evicted);
    kinetra::BodyHandle insert_terrain(const kinetra::Body &body) { return world_.insert(body); }
    void remove_terrain(kinetra::BodyHandle body);
    void arrange(std::span<const kinetra::Body> movers, std::size_t player);

    void sleep(kinetra::BodyHandle body) { world_.sleep(body); }
    void wake(kinetra::BodyHandle body) { world_.wake(body); }

    void translate_movers(kinetra::Vec2 offset);
    void set_gravity(kinetra::Vec2 gravity) { world_.gravity = gravity; }
    void set_rotational_sweep(kinetra::RotationalSweep sweep) { world_.rotational_sweep = sweep; }
    void step(float dt) { world_.step(dt); }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::World world_;
    std::vector<kinetra::BodyHandle> movers_;
    std::vector<std::size_t> mover_of_slot_;
    kinetra::BodyHandle player_{};

    void index_movers(std::size_t first);
};
}
