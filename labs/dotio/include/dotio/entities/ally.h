#pragma once

#include "dotio/ai/ally_state.h"
#include "dotio/entities/physics_object.h"
#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/route_follower.h>
#include <kinetra/simulation/state_text.h>

namespace dotio {
class Enemy;
class Simulation;

class Ally final : public PhysicsObject {
  public:
    static constexpr float radius = 18;
    static constexpr int full_hits = 10;
    static constexpr int ticks_per_shot = 3 * 60;
    static constexpr int ticks_per_gift = 45 * 60;
    static constexpr float gift_chance = 0.5f;
    static constexpr float shot_speed = 10;
    static constexpr float force = 1.15f;
    static constexpr float beside = 0.9f * Grid::cell_size;
    static constexpr float sight = 8 * Grid::cell_size;
    static constexpr float farthest = 12 * Grid::cell_size;

    explicit Ally(Simulation *world);

    void tick();
    void update(float delta);
    void shift(kinetra::Vec2 shift);
    void free(kinetra::Vec2 at);
    void hit();
    void leave();

    const Enemy *nearest_enemy() const;
    void find_way();
    void walk(float delta);
    void shoot(const Enemy &enemy);
    void leave_gift();

    template <class State> bool is() const { return states_.template is<State>(); }
    template <class Next> void enter() { states_.template change<Next>(*this); }
    const AllyStates &states() const { return states_; }
    const char *label() const {
        return states_.visit([](const auto &state) { return state.label; });
    }
    bool standing() const { return is<Follow>() || is<Fight>(); }
    int hits_left() const { return hits_left_; }
    float health() const { return float(hits_left_) / float(full_hits); }
    int shot_wait() const { return shot_wait_; }
    int gift_wait() const { return gift_wait_; }
    kinetra::Vec2 facing() const { return facing_; }
    const kinetra::RouteFollower &route() const { return route_; }
    Simulation &simulation() { return *simulation_; }
    void join(Simulation &world) { simulation_ = &world; }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    Simulation *simulation_{};
    AllyStates states_;
    kinetra::RouteFollower route_{route_settings};
    kinetra::Vec2 facing_{1, 0};
    int hits_left_{full_hits};
    int shot_wait_{};
    int gift_wait_{};

    bool sees_way_to(kinetra::Vec2 point) const;
    void rejoin_player();
};
}
