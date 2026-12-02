#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/inspector.h>

#include <optional>

namespace demo {
class Simulation;
/// Details for the currently selected agent, if it still belongs to the simulation.
std::optional<kinetra::InspectorSnapshot> inspect_agent(const Simulation &simulation);
/// Details for the agent whose home matches these world coordinates, if it is resident.
std::optional<kinetra::InspectorSnapshot> inspect_agent(const Simulation &simulation, kinetra::Vec2 home);
} // namespace demo
