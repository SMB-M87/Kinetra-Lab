#pragma once

#include <kinetra/simulation/math.h>

#include <optional>
#include <vector>

namespace dotio {
class Simulation;
class StaticObject;

std::vector<StaticObject *> moving_objects(Simulation &simulation);

std::vector<std::optional<kinetra::Vec2>> moving_positions(Simulation &simulation);
}
