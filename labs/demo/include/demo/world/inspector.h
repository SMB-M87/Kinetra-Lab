#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/inspector.h>

#include <optional>

namespace demo {
class Simulation;
std::optional<kinetra::InspectorSnapshot> inspect_agent(const Simulation &simulation);
std::optional<kinetra::InspectorSnapshot> inspect_agent(const Simulation &simulation, kinetra::Vec2 home);
}
