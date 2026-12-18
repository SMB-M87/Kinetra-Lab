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

/// An enemy: a body in a pool slot of the Simulation, driven by its AI state, one of the
/// state types of EnemyStates (dotio/ai/state.h).
///
/// Every update the Simulation calls update() (movement of the current state, separation from
/// neighbors); every third update the Application calls tick() (sight, contact, decisions).
class Enemy final : public PhysicsObject {
  public:
    /// A neighbor the latest update pushed the enemy out of: where it stood after the
    /// push, and its radius, in legacy pixels of the resident window.
    struct Contact {
        kinetra::Vec2 position{};
        float radius{};
    };

    /// Writes what changes while it runs to `out` as lines of state text
    /// (kinetra/simulation/state_text.h), for Simulation::store().
    void store_state(kinetra::StateWriter &out) const;
    /// Reads what store_state() wrote into one built with the same rules, whose simulation it keeps. Throws
    /// std::runtime_error for text it did not write.
    void restore_state(kinetra::StateReader &in);

  private:
    /// The bow; its cooldown counts down by the 20 Hz decision period.
    Weapon weapon_;
    /// Seconds between shots before DifficultySettings::fire_interval_multiplier scales it.
    float max_cooldown_{1.0f};
    /// The world this enemy belongs to; borrowed, it owns the enemy.
    Simulation *simulation_{};
    /// The current AI state, and what Recover remembers between its visits.
    EnemyStates states_;
    std::uint64_t generation_{};
    kinetra::Vec2 steering_{};
    /// The push of the latest update's separation step, and whether `steering_` came from
    /// the approach to a passing target instead of the state.
    kinetra::Vec2 separation_{};
    bool steered_passing_{};
    /// What the latest update recorded for the AIDS layer: the wanted velocity, the area it
    /// searched for neighbors (none when it did not move) and the neighbors it touched.
    kinetra::Vec2 wanted_{};
    std::optional<kinetra::Aabb> searched_;
    std::vector<Contact> contacts_;

    void player_bumped_into_enemy();
    /// Applies friction and moves the held body along its velocity over `delta` updates, then
    /// pushes it out of every simulated enemy it overlaps, in pool order, each push moving the
    /// enemy before the next is tested and moving the neighbor too. Each neighbor meets the
    /// enemy at the velocity of that move; afterwards the velocity is the enemy's displacement
    /// per update.
    void separate_from_neighbors(const float delta);
    /// Accelerates toward passing_target with the force of the current state, slowing down
    /// near it so the enemy stops there.
    void steer_passing(float delta);

  public:
    /// Range of `fear` for a spawned or reset enemy, drawn from Simulation::behavior_random(). Fear
    /// is in grid cells: the distance an attacking enemy keeps grows with it.
    static constexpr float spawn_fear_min = 2.0f, spawn_fear_max = 10.0f;
    /// Largest `fear` after a reload: a reloaded enemy is bolder than a fresh one.
    static constexpr float reloaded_fear_max = 6.0f;

    /// The player's position and velocity, set by the Simulation before every update; legacy
    /// pixels and legacy pixels per update.
    kinetra::Vec2 target{};
    kinetra::Vec2 target_velocity{};
    /// The trip along a route that the current state follows, with route_settings. It follows
    /// nothing while the state needs no route or found none; while it follows, its route has
    /// a waypoint left and its goal is the route's last waypoint.
    kinetra::RouteFollower route{route_settings};
    /// Where the enemy pursues to instead of the player while it is a member of the pursuit
    /// group (#248, PursuitPlanner): the center of its cell a few rounds down the group's line of
    /// best play, in legacy pixels of the resident window. Set before every decision tick at a
    /// strength above 0, cleared at 0, by a respawn and when the window streams; Pursue and a
    /// Kamikaze without sight plan their routes to the player through it.
    std::optional<kinetra::Vec2> pursuit_goal;
    /// The cell of the pursuit goal the route last planned to the player leads through; none
    /// when it led straight there. While the enemy has a pursuit goal, Pursue and Kamikaze plan
    /// again when it is not the goal's cell.
    std::optional<math::GridEntry> route_via;
    /// Where the enemy heads in a passing plan, in legacy pixels; set by the Simulation before
    /// every update, empty outside a plan. While set, it replaces the state's movement.
    std::optional<kinetra::Vec2> passing_target;
    /// How far the enemy keeps from the player when it attacks, in grid cells, scaled by the
    /// ammunition used; also the number of hidden cells it passes before taking a shelter.
    float fear{};
    /// Bolt hits it still takes; DifficultySettings::enemy_hits on spawn and reset.
    int hits_remaining{1};
    /// Whether the player was in sight at the last decision tick (no wall between them).
    bool line_of_sight{false};
    /// Invulnerable debug mode: a kamikaze contact does no damage, and the body shows the
    /// color of its state.
    bool invulnerable{false};
    /// Whether the AIDS layer draws this enemy's aids: wanted(), sensed_cells() and contacts(),
    /// which every update records for every enemy, so that a choice made while the world stands
    /// still shows at once. The Application sets it every frame for the enemies it draws them
    /// for. It changes no motion.
    bool aided{false};
    /// Outside the activity window: the enemy stands still and keeps no route.
    bool frozen{};
    /// Direction this enemy wanders in under WanderMode::steering, in radians in legacy
    /// coordinates: it points along (cos, sin), and +Y is down the screen. Kept in
    /// [-pi, pi]; initialize() and reset() draw a new one from Simulation::wander_random().
    float wander_heading{};
    /// Side this enemy turns to first when a wall blocks its wander heading: +1 adds to
    /// wander_heading, -1 subtracts. It changes only when the other side is the free one, so
    /// the enemy does not turn back and forth in front of a wall.
    float wander_side{1.f};

    Enemy();

    explicit Enemy(Simulation *world, kinetra::Vec2 position, kinetra::Vec2 target, float direction,
                   float fear);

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
    /// The velocity the latest update aimed for, in legacy pixels per update: under a
    /// passing target the speed its approach wanted toward it; otherwise the direction the
    /// state pushed in at the speed that push settles at under friction
    /// (settling_speed(steering_limit())). Zero when it did not move.
    kinetra::Vec2 wanted() const { return wanted_; }
    /// The cells the latest update searched for neighbors to push out of, as rows and columns
    /// of the Simulation's grid: those the enemy's body covers at its next position, inside
    /// the grid. Empty when it did not move.
    std::vector<dotio::math::GridEntry> sensed_cells() const;
    /// The neighbors the latest update touched and pushed out of. Empty when it touched none.
    std::span<const Contact> contacts() const { return contacts_; }
    /// The force of the current state in the Simulation's EnemyTuning, before
    /// DifficultySettings::movement_multiplier scales it, in legacy pixels per update.
    float state_force();
    /// The largest velocity change the current state applies in an update, in legacy pixels
    /// per update: state_force() times the movement multiplier. A debug view draws steering()
    /// and separation() as shares of it.
    float steering_limit();

    /// Movement of one update: the current state's execute(), or the approach to
    /// passing_target while that is set, then separation: a push out of each simulated enemy
    /// its body overlaps at its next position, one after another in pool order, found through
    /// Simulation::neighbors(). Does nothing while frozen.
    void update(float delta);

    /// The decision tick: counts the cooldown down, handles contact with the player (a
    /// kamikaze explodes, any other enemy is caught and rewards mana), updates
    /// line_of_sight and runs the current state's update(). Does nothing while frozen.
    void tick();

    /// Sets the hits of the world's difficulty and draws a wander heading. Call once the enemy
    /// sits in its pool slot.
    void initialize();

    Simulation &simulation();

    /// `planned`, a route planned from the enemy's position, smoothed as the simulation's
    /// EnemyTuning::paths asks (smooth_route(), #247): with the enemy's radius as its
    /// footprint and a fillet of the turn radius of the pursuit push, the pursue force times
    /// the difficulty's movement multiplier, at the speed it settles at. Counts the smoothing's
    /// fallbacks in the simulation. With smoothing off, `planned` unchanged.
    std::vector<kinetra::Vec2> smoothed(std::vector<kinetra::Vec2> planned);

    /// Whether the current AI state is `State`.
    template <class State> bool is() const { return states_.template is<State>(); }
    /// Leaves the current AI state and enters a new `Next`, from the next update on: the data
    /// of a visit starts afresh, and a state's Memory is the one its last visit left. A
    /// state's decision may call it for its own enemy; the decision then runs to its end.
    template <class Next> void enter() { states_.template change<Next>(*this); }
    /// The label, the color and the force of the current AI state.
    const EnemyStateTraits &state_traits() const {
        return states_.visit([](const auto &state) -> const EnemyStateTraits & { return state.traits; });
    }
    /// The state machine itself: the current state through visit() and get_if(), and the
    /// memory a state keeps between visits through memory(). Never move it during a visit.
    EnemyStates &states() { return states_; }
    const EnemyStates &states() const { return states_; }
    /// Whether no wall lies on the segment to the player.
    bool is_in_line_of_sight();
    /// The bow: arrows fired since the last reload and the cooldown.
    Weapon &weapon() { return weapon_; }
    const Weapon &weapon() const { return weapon_; }
    /// The larger axis distance to the player, in legacy pixels.
    float distance() const;

    /// Starts a cooldown of max_cooldown_ times the difficulty's fire interval multiplier.
    void reset_cooldown();
    /// Prepares a spawn: full hits, a new fear and wander heading, wander state, full
    /// ammunition, no route and no pursuit goal; activates the enemy.
    void reset();
};
} // namespace dotio
