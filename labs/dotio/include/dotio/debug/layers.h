#pragma once

#include <kinetra/view/input.h>
#include <kinetra/view/layer_set.h>

#include <cstddef>

namespace dotio {
/// The colors of the debug layers that are drawn in one color, for their menu rows.
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 1, 0.3f}, collisions{0.6f, 0.8f, 1}, active_agents{1, 1, 0},
    hiding_hits{0, 1, 0};
/// The parts of FORCES: what the AI state applied pink, which is no state's color; the
/// approach to a passing target cyan; the push out of neighbors violet; the result of them
/// white, as in every lab.
inline constexpr kinetra::Color state_force{1, 0.4f, 0.9f}, passing_force{0.2f, 0.9f, 1},
    separation_force{0.6f, 0.35f, 1}, result_force{1, 1, 1};
/// The parts of AIDS, as in Demo where the colors allow: the passing partner orange, since
/// pink is STATE's; the wanted velocity teal, the trail light gray and the searched cells
/// pale amber.
inline constexpr kinetra::Color encounter{1, 0.55f, 0.1f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
} // namespace layer_color

/// Dotio's debug layers, in the order of their menu rows. FORCES, AIDS and PATHS have parts,
/// which follow them (parent_layer); a part is drawn only while it and its layer are on. The
/// presentation draws what is on, in Debug Mode only.
enum class Layer {
    /// VELOCITY: the velocity arrow of every body.
    velocity,
    /// FORCES, and its parts, each drawn as its share of the enemy's steering limit: what the
    /// AI state applied in the last update; the approach to a passing target, which replaces
    /// the state's part; the push out of the neighbors the enemy touches; and the result,
    /// their sum.
    forces,
    state_force,
    passing_force,
    separation_force,
    result_force,
    /// AIDS, and its parts: for the selected enemy, or with `all_bodies` for every one, the
    /// partner of its planned pass, the velocity it wants as its share of the speed it can
    /// reach, its trail and the neighbor cells it searched for enemies to push out of.
    aids,
    encounter,
    wanted,
    trail,
    sensing,
    all_bodies,
    /// PATHS, and its parts: the routes of the enemies in the wander, pursue, kamikaze and
    /// recover state (RECOVERY in the menu).
    paths,
    wander_paths,
    pursue_paths,
    kamikaze_paths,
    recover_paths,
    /// COLLISION SHAPES.
    collision_shapes,
    /// ACTIVE AGENTS: a dot on every enemy that is not frozen.
    active_agents,
    /// AI STATES: the label of every enemy's state.
    ai_states,
    /// HIDING HITS: for a recovering enemy, where the line to the player meets a wall.
    hiding_hits,
};
/// The number of layers, parts included.
inline constexpr std::size_t layer_count = 21;

/// The layer `layer` is a part of, or `layer` itself when it is no part.
constexpr Layer parent_layer(Layer layer) {
    switch (layer) {
    case Layer::state_force:
    case Layer::passing_force:
    case Layer::separation_force:
    case Layer::result_force:
        return Layer::forces;
    case Layer::encounter:
    case Layer::wanted:
    case Layer::trail:
    case Layer::sensing:
    case Layer::all_bodies:
        return Layer::aids;
    case Layer::wander_paths:
    case Layer::pursue_paths:
    case Layer::kamikaze_paths:
    case Layer::recover_paths:
        return Layer::paths;
    default:
        return layer;
    }
}

/// Which of Dotio's debug layers and parts the debug menu has on, as one set: the menu's rows
/// change it (debug_menu) and the presentation reads it. STATISTICS and FRAME TIMES are rows
/// of the settings panel, not layers (Application::statistics, Application::frame_times).
using Layers = kinetra::LayerSet<Layer, layer_count, parent_layer>;

/// The set a new game starts with: no layer on, and the parts of FORCES and AIDS selected
/// except ALL BODIES, so a layer shows them all when it is switched on.
inline constexpr Layers starting_layers{Layer::state_force,  Layer::passing_force, Layer::separation_force,
                                        Layer::result_force, Layer::encounter,     Layer::wanted,
                                        Layer::trail,        Layer::sensing};
} // namespace dotio
