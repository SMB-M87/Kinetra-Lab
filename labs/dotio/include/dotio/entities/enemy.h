#pragma once

#include "dotio/ai/state.h"
#include "dotio/entities/physics_object.h"
#include "dotio/entities/weapon.h"
#include "dotio/navigation/cell.h"
#include "dotio/navigation/route.h"

#include <kinetra/simulation/state_text.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace dotio {
class Simulation;

class Enemy final : public PhysicsObject {
  public:
    struct Contact {
        kinetra::Vec2 position{};
        float radius{};
    };

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    Weapon weapon_;
    float max_cooldown_{1.0f};
    Simulation *simulation_{};
    EnemyStates states_;
    std::uint64_t generation_{};
    kinetra::Vec2 steering_{};
    kinetra::Vec2 separation_{};
    bool steered_passing_{};
    kinetra::Vec2 wanted_{};
    std::optional<kinetra::Aabb> searched_;
    std::vector<Contact> contacts_;
    bool elite_{};
    int full_hits_{1};

    void player_bumped_into_enemy();
    void strike_player();
    void restore_hits();
    void stand_up();
    void separate_from_neighbors(const float delta);
    void steer_passing(float delta);

  public:
    static constexpr float radius = 20, elite_radius = 28, hunter_radius = 27;
    static constexpr int elite_hits = 3, hunter_hits = 6;
    static constexpr float touch_damage = 30, hunter_touch_damage = 20, hunter_fire_interval = 4;
    static constexpr int decisions_per_touch = 20;
    static constexpr float spawn_fear_min = 2.0f, spawn_fear_max = 10.0f;
    static constexpr float reloaded_fear_max = 6.0f;

    kinetra::Vec2 target{};
    kinetra::Vec2 target_velocity{};
    kinetra::RouteFollower route{route_settings};
    std::optional<kinetra::Vec2> pursuit_goal;
    std::optional<math::GridEntry> route_via;
    std::optional<kinetra::Vec2> passing_target;
    float fear{};
    int hits_remaining{1};
    bool line_of_sight{false};
    bool invulnerable{false};
    bool aided{false};
    bool frozen{};
    float wander_heading{};
    float wander_side{1.f};

    Enemy();

    explicit Enemy(Simulation *world, kinetra::Vec2 position, kinetra::Vec2 target, float direction,
                   float fear);

    std::uint64_t generation() const { return generation_; }
    bool elite() const { return elite_; }
    void set_elite(bool elite);
    int full_hits() const { return full_hits_; }
    void hunt(kinetra::Vec2 from);
    kinetra::Vec2 heading() const;
    bool hunter() const { return is_active && is<Hunt>(); }
    kinetra::Vec2 steering() const { return steering_; }
    bool steered_passing() const { return steered_passing_; }
    kinetra::Vec2 separation() const { return separation_; }
    kinetra::Vec2 wanted() const { return wanted_; }
    std::vector<dotio::math::GridEntry> sensed_cells() const;
    std::span<const Contact> contacts() const { return contacts_; }
    float state_force();
    float steering_limit();

    void join(Simulation &world) { simulation_ = &world; }
    void update(float delta);

    void tick();

    void initialize();

    Simulation &simulation();

    std::vector<kinetra::Vec2> smoothed(std::vector<kinetra::Vec2> planned);
    std::vector<kinetra::Vec2> smoothed(kinetra::Vec2 from, std::vector<kinetra::Vec2> planned);

    template <class State> bool is() const { return states_.template is<State>(); }
    template <class Next> void enter() { states_.template change<Next>(*this); }
    const EnemyStateTraits &state_traits() const {
        return states_.visit([](const auto &state) -> const EnemyStateTraits & { return state.traits; });
    }
    EnemyStates &states() { return states_; }
    const EnemyStates &states() const { return states_; }
    bool is_in_line_of_sight();
    Weapon &weapon() { return weapon_; }
    const Weapon &weapon() const { return weapon_; }
    float distance() const;

    void reset_cooldown();
    void reset();
};
}
