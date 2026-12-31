#pragma once
#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/layer_set.h>

#include <cstddef>
#include <cstdint>

namespace i4sim {
inline constexpr kinetra::ZoomLimits zoom_limits{0.005f, 10};

enum class Layer : std::uint8_t {
    grid,
    reservations,
    paths,
    forces,
    borders,
    detection,
    contact_shapes,
    routes,
    retreat_targets,
    passing_targets,
    seek_force,
    collision_force,
    border_force,
    predictive_force,
    velocity,
    result_force,
    walls,
    traffic_zones,
    aids,
    encounter,
    wanted,
    trail,
    sensing,
    all_movers,
};
inline constexpr std::size_t layer_count = 24;

constexpr Layer parent_layer(Layer layer) {
    switch (layer) {
    case Layer::routes:
    case Layer::retreat_targets:
    case Layer::passing_targets:
        return Layer::paths;
    case Layer::seek_force:
    case Layer::collision_force:
    case Layer::border_force:
    case Layer::predictive_force:
    case Layer::result_force:
        return Layer::forces;
    case Layer::walls:
    case Layer::traffic_zones:
        return Layer::borders;
    case Layer::encounter:
    case Layer::wanted:
    case Layer::trail:
    case Layer::sensing:
    case Layer::all_movers:
        return Layer::aids;
    default:
        return layer;
    }
}

struct ViewLayers : kinetra::LayerSet<Layer, layer_count, parent_layer> {
    static constexpr ViewLayers none() { return {}; }
};

inline constexpr ViewLayers starting_layers{
    ViewLayers::all_except({Layer::reservations, Layer::contact_shapes, Layer::aids, Layer::all_movers})};
}
