#pragma once

#include <kinetra/simulation/math.h>

#include <optional>
#include <vector>

namespace dotio {
class Simulation;
class StaticObject;

/// The player and every enemy, arrow and bolt slot of `simulation`, in a fixed order: the
/// objects that move each tick and that drawing interpolates. Pointers stay valid as long as
/// the simulation.
std::vector<StaticObject *> moving_objects(Simulation &simulation);

/// Positions of moving_objects() including the window's offset, so a streaming shift between
/// two snapshots cancels out; empty for an inactive slot.
std::vector<std::optional<kinetra::Vec2>> moving_positions(Simulation &simulation);
} // namespace dotio
