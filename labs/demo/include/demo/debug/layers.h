#pragma once

#include <kinetra/view/input.h>
#include <kinetra/view/layer_set.h>
#include <kinetra/view/ui/theme.h>

#include <cstddef>

namespace demo {
namespace layer_color {
inline constexpr kinetra::Color vectors{0.8f, 0.95f, 0.4f}, paths{0.3f, 0.7f, 1}, collisions{1, 0.4f, 0.4f},
    active_agents{1, 1, 0}, home_range{0.75f, 0.5f, 1};
inline constexpr kinetra::Color seek_force{0, 1, 0}, avoidance_force{1, 0.15f, 0.15f},
    separation_force{0.85f, 0.35f, 1}, result_force{1, 1, 1};
inline constexpr kinetra::Color encounter{1, 0.25f, 0.6f}, wanted{0.2f, 0.95f, 0.8f}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.85f, 0.5f};
inline constexpr kinetra::Color showcase = kinetra::ui::default_theme().colors.categories[0];
}

enum class Layer {
    velocity,
    forces,
    seek,
    avoidance,
    separation,
    result,
    aids,
    encounter,
    wanted,
    trail,
    sensing,
    all_bodies,
    paths,
    collision_shapes,
    active_agents,
    home_range,
    showcase,
};
inline constexpr std::size_t layer_count = 17;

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

using Layers = kinetra::LayerSet<Layer, layer_count, parent_layer>;

inline constexpr Layers starting_layers{
    Layer::velocity,  Layer::seek,   Layer::avoidance, Layer::separation, Layer::result,
    Layer::encounter, Layer::wanted, Layer::trail,     Layer::sensing,    Layer::paths};
}
