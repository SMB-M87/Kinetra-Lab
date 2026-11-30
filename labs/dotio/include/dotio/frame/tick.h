#pragma once

#include <kinetra/simulation/math.h>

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

/// One game tick of Dotio, at 60 Hz: the player moves and is pushed out of the walls, the
/// window streams around it, the player shoots, every third tick the active enemies that are
/// not frozen decide (20 Hz), and then the enemies, the crates, the bolts and the arrows
/// move, in that order; the player's health and mana are clamped to their maximum last.
class GameTick {
  public:
    /// Runs one tick of `simulation`. `aim`, in legacy pixels of the window, follows the
    /// window when it streams. Returns whether the enemies decided in it.
    bool run(Simulation &simulation, const TickInput &input, kinetra::Vec2 &aim);

  private:
    /// Ticks since the enemies last decided, counting to three.
    int phase_{};
};
} // namespace dotio
