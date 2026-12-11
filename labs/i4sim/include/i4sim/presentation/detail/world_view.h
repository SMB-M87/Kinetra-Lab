#pragma once
// Drawing of the factory floor: everything of an i4sim frame that is placed in the world.
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <functional>
#include <optional>

namespace i4sim {
/// Clear color of a frame that shows a factory.
inline constexpr kinetra::Color world_background{0.045f, 0.055f, 0.07f};

/// World length of a debug arrow at its limit, in mover extents: the blueprint's largest mover
/// extent, twice the half extent, so a full arrow reaches half a mover beyond the mover it
/// starts in and no further than its nearest neighbors on a crowded floor.
inline constexpr float arrow_reference_extents = 1;
/// World length of a debug arrow at its limit on the floor of `simulation`, in millimeters: a
/// velocity at SPEED and a force at FORCE are this long, and half of either is half as long
/// (kinetra::arrow_vector).
inline float arrow_reference(const Simulation &simulation) {
    return arrow_reference_extents * simulation.blueprint().mover_max_extent;
}

/// The trail of a mover by its index, or null for none (FactoryController::trail()).
using MoverTrails = std::function<const kinetra::Trail *(std::size_t)>;

/// Draws the factory inside a frame that the caller began with Runtime::begin: the floor
/// and its cells, the producers, the movers between their last two ticks, the layers that
/// `layers` turns on, and a name label for every mover and producer.
///
/// `selected_mover` gets a marker; an index outside the fleet marks nothing. The AIDS layer
/// draws what Simulation::motion().aids() recorded and, for TRAIL, the trails that `trails` gives; an
/// empty `trails` draws none. Pass ViewLayers::none() to draw the plain factory. Reads the
/// simulation only.
void draw_world(kinetra::Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                std::optional<std::size_t> selected_mover, const MoverTrails &trails = {});

/// Registers with `frame`, for explain mode, the bodies draw_world() draws, in its order and
/// where it draws them: the floor, its forbidden cells, each producer with its processing
/// place, and each mover with the card of who chose its goal (labs/i4sim/README.md, "The
/// objects"). The debug layers are explained by their rows in the debug menu.
void explain_world(kinetra::ui::Frame &frame, const Simulation &simulation);

/// The color draw_world() draws `layer` in, for a swatch beside its debug-menu row. Empty
/// for a layer drawn as a tint or in several colors: the heatmap, PATHS, FORCES, BORDERS and
/// the traffic zones.
std::optional<kinetra::Color> layer_color(Layer layer);
} // namespace i4sim
