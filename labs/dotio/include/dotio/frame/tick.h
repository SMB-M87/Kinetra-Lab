#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/pipeline.h>
#include <kinetra/view/debug_steer.h>

#include <array>

namespace dotio {
class Simulation;

/// What one game tick takes from the frame's commands.
struct TickInput {
    /// The player's heading in legacy coordinates (+Y down), at most unit length; zero stands.
    kinetra::Vec2 heading{};
    /// Fire a bolt at the aim this tick.
    bool shoot{};
    /// The invulnerable debug mode: Debug Mode with INVULNERABLE.
    bool invulnerable{};
};

/// What the systems of one game tick work on, and what they tell the caller: made anew for
/// every tick. The references must outlive the run.
struct TickContext {
    Simulation &simulation;
    const TickInput &input;
    /// The aim in legacy pixels of the window; StreamWindow moves it when the window streams.
    kinetra::Vec2 &aim;
    /// Whether the enemies decided in this tick; Decide sets it.
    bool decided{};
};

// The systems of a game tick, in the order GameTick runs them. Each is one part of the tick
// on a TickContext and keeps no state of its own.

/// The player takes the input's heading and moves one update; not while the round is over
/// (Simulation::round_over()).
struct MovePlayer {
    void run(TickContext &tick);
};
/// The window streams around the player, and the aim follows it.
struct StreamWindow {
    void run(TickContext &tick);
};
/// The player is pushed out of the walls.
struct ConstrainPlayer {
    void run(TickContext &tick);
};
/// The player fires a bolt at the aim when the input asks for it, while the round runs.
struct ShootBolt {
    void run(TickContext &tick);
};
/// The decision of every active enemy that is not frozen (Enemy::tick): contact, sight and
/// the decision of its AI state, after the pursuit group's search (Simulation::plan_pursuits).
/// GameTick runs it every third tick, 20 Hz.
struct Decide {
    void run(TickContext &tick);
};
/// PASSING: the enemies' passing step of the update, before they move
/// (Simulation::pass_enemies). The PASSING setting is its switch: while it is off, the step
/// only forgets the passing events of the last update.
struct PassEnemies {
    void run(TickContext &tick);
};
/// One update of the enemies: movement, separation and walls.
struct MoveEnemies {
    void run(TickContext &tick);
};
/// One update of the crates and their contacts.
struct MoveCrates {
    void run(TickContext &tick);
};
/// One update of the bolts and their hits.
struct MoveBolts {
    void run(TickContext &tick);
};
/// One update of the arrows and their hits.
struct MoveArrows {
    void run(TickContext &tick);
};
/// The player's health and mana are clamped to their maximum, after the rewards of contact
/// kills and projectile kills; then the tick ends for the round's numbers
/// (Simulation::finish_tick()).
struct ClampPlayer {
    void run(TickContext &tick);
};

/// One game tick of Dotio, at 60 Hz, as a kinetra::Pipeline: the player moves, the window
/// streams around it, the player is pushed out of the walls and shoots, every third tick the
/// enemies decide (20 Hz), the enemies pass each other, and then the enemies, the crates, the
/// bolts and the arrows move, in that order; the player's health and mana are clamped last.
///
/// It holds the count to the enemies' next decision, so one GameTick runs one game. Run it
/// with a new TickContext per tick; TickContext::decided says whether the enemies decided.
/// Every system is on unless the debug menu's SYSTEMS rows switch one off (game_systems):
/// every recorded result is a run of all of them.
using GameTick = kinetra::Pipeline<TickContext, MovePlayer, StreamWindow, ConstrainPlayer, ShootBolt,
                                   kinetra::Every<3, Decide>, PassEnemies, MoveEnemies, MoveCrates, MoveBolts,
                                   MoveArrows, ClampPlayer>;

/// Every system of GameTick, in tick order, with the label the debug menu's SYSTEMS section
/// and the `systems off` line give it. Each may be switched off as a debug function: none
/// writes what a later system needs without a guard in its reader. PassEnemies has no row,
/// because the PASSING setting (ENEMIES) is its switch.
inline constexpr std::array<kinetra::SystemSwitch, GameTick::size> game_systems{{
    {"MOVE PLAYER", 0},
    {"STREAM WINDOW", 1},
    {"CONSTRAIN PLAYER", 2},
    {"SHOOT BOLT", 3},
    {"DECIDE", 4},
    {"PASS ENEMIES", 5, false},
    {"MOVE ENEMIES", 6},
    {"MOVE CRATES", 7},
    {"MOVE BOLTS", 8},
    {"MOVE ARROWS", 9},
    {"CLAMP PLAYER", 10},
}};

/// The index of the enemies' decisions (Decide, in its Every) in GameTick, for a timing hook.
inline constexpr std::size_t decide_system = 4;
static_assert(game_systems[decide_system].label == "DECIDE" &&
              game_systems[decide_system].index == decide_system);
} // namespace dotio
