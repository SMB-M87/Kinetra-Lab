#pragma once
// The Demo's debug layers: which exist, which is a part of which, what a session starts with,
// and their colors. The debug menu's rows switch them (demo/debug/menu.h); the renderer and
// the status line read them.

#include <kinetra/view/input.h>
#include <kinetra/view/layer_set.h>
#include <kinetra/view/ui/theme.h>

#include <cstddef>

namespace demo {
/// The colors of the Demo's debug layers: what the renderer draws them in and what their
/// menu rows show as swatches.
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 0.95f, 0.4f}, paths{0.3f, 0.7f, 1}, collisions{1, 0.4f, 0.4f},
    active_agents{1, 1, 0}, home_range{0.75f, 0.5f, 1};
/// The parts of FORCES, as i4sim draws its seek and collision forces: seek green, avoidance
/// red; separation violet; the result of them white, as in every lab.
inline constexpr kinetra::Color seek_force{0, 1, 0}, avoidance_force{1, 0.15f, 0.15f},
    separation_force{0.85f, 0.35f, 1}, result_force{1, 1, 1};
/// The parts of AIDS: the predicted encounter pink, the wanted velocity teal, the trail
/// light gray and the sensing range pale amber, apart from every other layer's color.
inline constexpr kinetra::Color encounter{1, 0.25f, 0.6f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
/// SHOWCASE: the default theme's first category color, so it follows a new pick of the
/// default theme (#255).
inline constexpr kinetra::Color showcase = kinetra::ui::default_theme().colors.categories[0];
} // namespace layer_color

/// The Demo's debug layers and their parts, in the order of the LAYERS rows.
enum class Layer {
    /// VELOCITY: the velocity arrow of every mover, as long as its share of MAX SPEED.
    velocity,
    /// FORCES: the steering forces of every steered body, in the parts that are shown, each
    /// as long as its share of ACCELERATION.
    forces,
    /// The parts of FORCES: seek toward the target, avoidance of neighbors and obstacles,
    /// separation (legacy steering only), and the result, the acceleration that is applied
    /// after all of them and the limit.
    seek,
    avoidance,
    separation,
    result,
    /// AIDS: the motion aids of the selected agent, or with ALL BODIES of every steered body.
    aids,
    /// The parts of AIDS: the neighbor behind a predicted encounter, the velocity the body
    /// wants as long as its share of MAX SPEED, its trail, its sensing range with the
    /// neighbors it took, and ALL BODIES, which aids every steered body instead of the
    /// selected agent.
    encounter,
    wanted,
    trail,
    sensing,
    all_bodies,
    /// PATHS: the planned routes of the player and of agents that follow one.
    paths,
    /// COLLISION SHAPES: outlines of the collision shapes.
    collision_shapes,
    /// ACTIVE AGENTS: a dot on every agent that is awake.
    active_agents,
    /// HOME RANGE: a line from every awake agent to its home, and the home range of the
    /// selected agent.
    home_range,
    /// SHOWCASE: what the scenario's showcase script steers by: a shuttle's stops, a follow
    /// script's lures with their loops, and its formation slots.
    showcase,
};
/// The number of values of Layer.
inline constexpr std::size_t layer_count = 17;

/// The layer `layer` is a part of: FORCES for its four parts, AIDS for its five, and the
/// layer itself for every other.
constexpr Layer parent_layer(Layer layer) {
    switch (layer) {
    case Layer::seek:
    case Layer::avoidance:
    case Layer::separation:
    case Layer::result:
        return Layer::forces;
    case Layer::encounter:
    case Layer::wanted:
    case Layer::trail:
    case Layer::sensing:
    case Layer::all_bodies:
        return Layer::aids;
    default:
        return layer;
    }
}

/// Which debug layers the Demo draws: the debug menu's one store of them. A part shows only
/// while it and its layer are selected (`shows`).
using Layers = kinetra::LayerSet<Layer, layer_count, parent_layer>;

/// What a session starts with: VELOCITY and PATHS, so a scenario opens on motion and routes
/// without the clutter of the other layers, and every part of FORCES and AIDS except ALL
/// BODIES, so a layer switched on shows all of its parts.
inline constexpr Layers starting_layers{
    Layer::velocity,  Layer::seek,   Layer::avoidance, Layer::separation, Layer::result,
    Layer::encounter, Layer::wanted, Layer::trail,     Layer::sensing,    Layer::paths};
} // namespace demo
