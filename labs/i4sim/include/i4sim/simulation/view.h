#pragma once
#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>

#include <bitset>
#include <cstddef>
#include <cstdint>

namespace i4sim {
inline constexpr kinetra::ZoomLimits zoom_limits{0.005f, 10};

enum class Layer : std::uint8_t {
    grid,
    heatmap,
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

class ViewLayers {
  public:
    ViewLayers() {
        selected_.set();
        selected_.reset(index(Layer::heatmap));
        selected_.reset(index(Layer::contact_shapes));
        selected_.reset(index(Layer::aids));
        selected_.reset(index(Layer::all_movers));
    }
    static ViewLayers none() {
        ViewLayers layers;
        layers.selected_.reset();
        return layers;
    }
    bool selected(Layer layer) const { return selected_.test(index(layer)); }
    void toggle(Layer layer) { selected_.flip(index(layer)); }
    bool shows(Layer layer) const { return selected(layer) && selected(parent_layer(layer)); }

  private:
    static std::size_t index(Layer layer) { return static_cast<std::size_t>(layer); }
    std::bitset<layer_count> selected_;
};
}
