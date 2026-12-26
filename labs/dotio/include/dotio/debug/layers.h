#pragma once

#include <kinetra/view/input.h>
#include <kinetra/view/layer_set.h>

#include <cstddef>

namespace dotio {
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 1, 0.3f}, collisions{0.6f, 0.8f, 1}, active_agents{1, 1, 0},
    hiding_hits{0, 1, 0};
inline constexpr kinetra::Color state_force{1, 0.4f, 0.9f}, passing_force{0.2f, 0.9f, 1},
    separation_force{0.6f, 0.35f, 1}, result_force{1, 1, 1};
inline constexpr kinetra::Color encounter{1, 0.55f, 0.1f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
inline constexpr kinetra::Color plan{0.8f, 0.475f, 0.655f}, plan_player{0.9f, 0.7f, 0.5f};
}

enum class Layer {
    velocity,
    forces,
    state_force,
    passing_force,
    separation_force,
    result_force,
    aids,
    encounter,
    wanted,
    trail,
    sensing,
    all_bodies,
    paths,
    wander_paths,
    pursue_paths,
    kamikaze_paths,
    recover_paths,
    plan,
    collision_shapes,
    active_agents,
    ai_states,
    hiding_hits,
};
inline constexpr std::size_t layer_count = 22;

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

using Layers = kinetra::LayerSet<Layer, layer_count, parent_layer>;

inline constexpr Layers starting_layers{Layer::state_force,  Layer::passing_force, Layer::separation_force,
                                        Layer::result_force, Layer::encounter,     Layer::wanted,
                                        Layer::trail,        Layer::sensing};
}
