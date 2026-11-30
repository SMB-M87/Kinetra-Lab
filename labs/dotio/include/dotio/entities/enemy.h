#pragma once

#include "dotio/ai/state.h"
#include "dotio/entities/physics_object.h"
#include "dotio/navigation/route.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace dotio {
class World;

/// An enemy: a body in a pool slot of the World, driven by the AI state it points at. It
/// embeds one object of every state; the states point back at it, so an enemy must not be
/// copied once initialize() bound them (the pool copies enemies only before that).
///
/// Every update the World calls update() (movement of the current state, separation from
/// neighbors); every third update the Application calls tick() (sight, contact, decisions).
class Enemy final : public PhysicsObject {
  public:
    /// A neighbor the latest aided update pushed the enemy out of: where it stood after the
    /// push, and its radius, in legacy pixels of the resident window.
    struct Contact {
        kinetra::Vec2 position{};
        float radius{};
    };

  private:
    /// Seconds until the next shot or reload step; counts down by the 20 Hz decision period.
    float cooldown_{};
    /// Seconds between shots before DifficultySettings::fire_interval_multiplier scales it.
    float max_cooldown_{1.0f};
    /// Arrows fired since the last reload, counted from 1; ammo_capacity means empty.
    int ammo_{1};
    /// Cooldowns spent pursuing without sight; compared with the pursuit cycles.
    int countdown_{0};
    static constexpr int ammo_capacity = 10;
    /// The world this enemy belongs to; borrowed, it owns the enemy.
    World *world_{};
    /// The current state: one of the embedded states below.
    State *state_{};
    AttackState attack_;
    WanderState wander_;
    PursueState pursue_;
    RecoverState recover_;
    KamikazeState kamikaze_;
    std::uint64_t generation_{};
    kinetra::Vec2 steering_{};
    /// The push of the latest update's separation step, and whether `steering_` came from
    /// the approach to a passing target instead of the state.
    kinetra::Vec2 separation_{};
    bool steered_passing_{};
    /// What the latest aided update recorded for the AIDS layer (aided).
    kinetra::Vec2 wanted_{};
    std::vector<dotio::math::GridEntry> sensed_cells_;
    std::vector<Contact> contacts_;

    void player_bumped_into_enemy();
    void spatial_partitioning(const float delta);
    /// Accelerates toward passing_target with the force of the current state, slowing down
    /// near it so the enemy stops there.
    void steer_passing(float delta);

  public:
    /// Range of `fear` for a spawned or reset enemy, drawn from World::behavior_random(). Fear
    /// is in grid cells: the distance an attacking enemy keeps grows with it.
    static constexpr float spawn_fear_min = 2.0f, spawn_fear_max = 10.0f;
    /// Largest `fear` after a reload: a reloaded enemy is bolder than a fresh one.
    static constexpr float reloaded_fear_max = 6.0f;

    /// The player's position and velocity, set by the World before every update; legacy
    /// pixels and legacy pixels per update.
    kinetra::Vec2 target{};
    kinetra::Vec2 target_velocity{};
    /// The route the current state follows; empty while it needs none or found none.
    dotio::Route path;
    /// Where the enemy heads in a passing plan, in legacy pixels; set by the World before
    /// every update, empty outside a plan. While set, it replaces the state's movement.
    std::optional<kinetra::Vec2> passing_target;
    /// How far the enemy keeps from the player when it attacks, in grid cells, scaled by the
    /// ammunition used; also the number of hidden cells it passes before taking a shelter.
    float fear{};
    /// Bolt hits it still takes; DifficultySettings::enemy_hits on spawn and reset.
    int hits_remaining{1};
    /// Whether the player was in sight at the last decision tick (no wall between them).
    bool line_of_sight{false};
    /// Invulnerable debug mode: a kamikaze contact does no damage.
    bool debug{false};
    /// Whether update() records the aids of the AIDS layer: wanted(), sensed_cells() and
    /// contacts(). The Application sets it before each update for the enemies it draws them
    /// for. Recording changes no motion.
    bool aided{false};
    /// Outside the activity window: the enemy stands still and keeps no route.
    bool frozen{};
    /// Direction this enemy wanders in under WanderMode::steering, in radians in legacy
    /// coordinates: it points along (cos, sin), and +Y is down the screen. Kept in
    /// [-pi, pi]; initialize() and reset() draw a new one from World::wander_random().
    float wander_heading{};
    /// Side this enemy turns to first when a wall blocks its wander heading: +1 adds to
    /// wander_heading, -1 subtracts. It changes only when the other side is the free one, so
    /// the enemy does not turn back and forth in front of a wall.
    float wander_side{1.f};

    Enemy();

    explicit Enemy(World *world, kinetra::Vec2 position, kinetra::Vec2 target, float direction, float fear);

    ~Enemy() override = default;
    /// Lifetime counter for this pool slot. reset() begins a new lifetime.
    std::uint64_t generation() const { return generation_; }
    /// Velocity change applied by the AI state during the latest update, in legacy pixels/update;
    /// while a passing target is set, by the approach to it, which replaces the state's movement
    /// (steered_passing()).
    kinetra::Vec2 steering() const { return steering_; }
    /// Whether steering() of the latest update was the approach to a passing target.
    bool steered_passing() const { return steered_passing_; }
    /// Velocity change of the latest update's separation step: the push out of the neighbors
    /// the enemy would overlap after its move, in legacy pixels per update. It is a contact
    /// push, not a prediction: zero until the bodies touch.
    kinetra::Vec2 separation() const { return separation_; }
    /// The velocity the latest aided update aimed for, in legacy pixels per update: under a
    /// passing target the speed its approach wanted toward it; otherwise the direction the
    /// state pushed in at the speed that push settles at under friction
    /// (settling_speed(steering_limit())). Zero when it did not move or was not aided.
    kinetra::Vec2 wanted() const { return wanted_; }
    /// The partition cells the latest aided update searched for neighbors to push out of, as
    /// rows and columns of the World's grid: the cell of the enemy's next position and those
    /// its body reaches into. Empty when it was not aided.
    std::span<const dotio::math::GridEntry> sensed_cells() const { return sensed_cells_; }
    /// The neighbors the latest aided update touched and pushed out of. Empty when it touched
    /// none or was not aided.
    std::span<const Contact> contacts() const { return contacts_; }
    /// The force of the current state in the World's EnemyTuning, before
    /// DifficultySettings::movement_multiplier scales it, in legacy pixels per update.
    float state_force();
    /// The largest velocity change the current state applies in an update, in legacy pixels
    /// per update: state_force() times the movement multiplier. A debug view draws steering()
    /// and separation() as shares of it.
    float steering_limit();

    /// Movement of one update: the current state's execute(), or the approach to
    /// passing_target while that is set, then separation from the neighbors in its partition
    /// cells. Does nothing while frozen.
    void update(float delta) override;

    /// The decision tick: counts the cooldown down, handles contact with the player (a
    /// kamikaze explodes, any other enemy is caught and rewards mana), updates
    /// line_of_sight and runs the current state's update(). Does nothing while frozen.
    void tick() override;

    /// Draws the body in its state's color in Debug Mode, red otherwise.
    void draw(dotio::Renderer &renderer) override;

    /// Binds the embedded states to this enemy, starts in wander and draws a wander heading.
    /// Call once the enemy sits in its pool slot.
    void initialize();

    World &get_world();

    State &get_state();
    /// Makes `state`, one of this enemy's embedded states, the current one.
    void set_state(State &state);

    State &get_wander_state();
    State &get_attack_state();
    State &get_pursue_state();
    State &get_recover_state();
    State &get_kamikaze_state();

    bool is_attacking();
    bool is_wandering();
    bool is_pursueing();
    bool is_recovering();
    bool is_kamikazing();
    /// Whether no wall lies on the segment to the player.
    bool is_in_line_of_sight();
    /// Ten arrows fired since the last reload.
    bool is_out_of_ammo() const;
    /// At most one arrow left to reload.
    bool has_reloaded_ammo() const;
    /// Whether the pursuit has used all its cycles (DifficultySettings::pursuit_cycles).
    bool pursue_countdown_passed() const;

    int get_ammo() const;
    float get_cooldown() const;
    /// Arrows fired since the last reload as a fraction of the capacity.
    float ammo_used_ratio() const;
    /// The larger axis distance to the player, in legacy pixels.
    float distance() const;

    void ammo_fired();
    /// Reloads two arrows.
    void ammo_recovered();
    void pursue_countdown();
    /// Starts a cooldown of max_cooldown_ times the difficulty's fire interval multiplier.
    void reset_cooldown();
    void reset_pursue();
    /// Prepares a spawn: full hits, a new fear and wander heading, wander state, full
    /// ammunition, no route; activates the enemy.
    void reset();
};
} // namespace dotio
