#pragma once
// Drawing of the factory floor: everything of an i4sim frame that is placed in the world.
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/trail.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <functional>
#include <optional>

namespace i4sim {
/// Clear color of a frame that shows a factory.
inline constexpr kinetra::Color world_background{0.045f, 0.055f, 0.07f};

// Every set of colors below is told apart under normal, protan, deutan and tritan vision
// (kinetra::find_clash, labs/shared/tests/palette_tests.cpp, SMB-M87/Kinetra-Lab#501).

/// The arrows on a mover: the steering components of the FORCES layer and their result,
/// white as in every lab, and the VELOCITY layer. The components take the theme's
/// categories (Okabe-Ito hues), each near its old hue: seek green, collision vermilion,
/// border orange, predictive purple, velocity sky blue.
namespace force_color {
inline constexpr auto categories = kinetra::ui::default_theme().colors.categories;
inline constexpr kinetra::Color seek = categories[2], collision = categories[5], border = categories[0],
                                predictive = categories[6], result{1, 1, 1}, velocity = categories[1];
/// Every arrow color: seek, collision, border, predictive, result, then velocity.
inline constexpr std::array all{seek, collision, border, predictive, result, velocity};
} // namespace force_color

/// The parts of AIDS: the encounter green, the wanted velocity lavender, the trail light gray
/// and what steering took cream. They are drawn from the same mover as the arrows of
/// force_color and target_color, so the three sets are told apart together; Demo's encounter
/// pink, teal and pale amber clashed with them.
namespace aid_color {
inline constexpr kinetra::Color encounter{0.4f, 0.9f, 0.4f}, wanted{0.6f, 0.5f, 1}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.9f, 0.7f};
/// Every AIDS color: encounter, wanted, trail, then sensing.
inline constexpr std::array all{encounter, wanted, trail, sensing};
} // namespace aid_color

/// A mover's body: gray, red while held or in contact, and the selected mover's yellow.
namespace mover_color {
inline constexpr kinetra::Color normal{.7f, .7f, .7f}, alert{1, 0, 0}, selection{1, 1, 0};
/// Every mover color: normal, alert, then selection.
inline constexpr std::array all{normal, alert, selection};
} // namespace mover_color

/// A producer by model: the robots have their brand colors, the manual station is pale blue,
/// and a blocked producer of any model turns salmon, apart from the route that ends at it.
namespace producer_color {
inline constexpr kinetra::Color kuka{.75f, .375f, 0}, staubli{.8f, .7f, .1f}, viper{1, 1, 1},
    manual{0.55f, 0.8f, 0.9f}, blocked{0.85f, 0.5f, 0.4f};
/// Every producer color: kuka, staubli, viper, manual, then blocked.
inline constexpr std::array all{kuka, staubli, viper, manual, blocked};
} // namespace producer_color

/// The TRAFFIC ZONES: a junction, a corridor and the exit space either reserved.
namespace traffic_color {
inline constexpr kinetra::Color junction{0, 0.8f, 1}, corridor{0.2f, 0.5f, 1}, exit_reservation{0.6f, 1, 0};
/// Every traffic color: junction, corridor, then exit reservation.
inline constexpr std::array all{junction, corridor, exit_reservation};
} // namespace traffic_color

/// Where a mover goes: its route blue, the target it retreats to mauve and the one it passes
/// by purple. Drawn from the same mover as force_color and aid_color and told apart with them
/// and its body; a route runs through, and a target can lie in, the traffic zones, so they are
/// told apart from traffic_color too.
namespace target_color {
inline constexpr kinetra::Color route{0.15f, 0.3f, 1}, retreat{0.6f, 0.4f, 0.65f}, passing{0.7f, 0.15f, 0.8f};
/// Every target color: route, retreat, then passing.
inline constexpr std::array all{route, retreat, passing};
} // namespace target_color

/// The HEATMAP's color of a free cell at `share` of the full weight, from 0 to 1: from the
/// floor's color to orange, mixed in OKLab so that its lightness rises evenly under every
/// color vision (kinetra::mix_perceptual).
kinetra::Color heatmap_color(float share);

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
/// place, and each mover with the card of who chose its goal (labs/i4sim/docs/cards.md, "The
/// objects"). The debug layers are explained by their rows in the debug menu.
void explain_world(kinetra::ui::Frame &frame, const Simulation &simulation);

/// The color draw_world() draws `layer` in, for a swatch beside its debug-menu row. Empty
/// for a layer drawn as a tint or in several colors: the heatmap, PATHS, FORCES, BORDERS and
/// the traffic zones.
std::optional<kinetra::Color> layer_color(Layer layer);
} // namespace i4sim
