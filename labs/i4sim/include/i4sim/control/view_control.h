#pragma once
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/trail.h>
#include <kinetra/view/zoom_control.h>

#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim {
class ViewControl {
  public:
    ViewControl() = default;
    ViewControl(const ViewControl &) = delete;
    ViewControl &operator=(const ViewControl &) = delete;

    const ViewLayers &layers() const { return layers_; }
    ViewLayers &layers() { return layers_; }
    void toggle_layer(Layer layer) { layers_.toggle(layer); }

    std::optional<std::size_t> selected_mover() const { return selected_mover_; }
    std::optional<std::size_t> selected_producer() const { return selected_producer_; }
    std::optional<int> selected_aisle() const { return selected_aisle_; }
    void select_aisle(int origin) {
        selected_aisle_ = origin;
        selected_producer_.reset();
    }
    void clear_selected_aisle() { selected_aisle_.reset(); }
    void select_mover(std::size_t index) {
        selected_mover_ = index;
        selected_producer_.reset();
        selected_aisle_.reset();
    }
    void select_producer(std::size_t index) {
        selected_producer_ = index;
        selected_aisle_.reset();
    }
    void clear_selected_mover() { selected_mover_.reset(); }
    void clear_selected_producer() { selected_producer_.reset(); }
    void forget_selection() {
        selected_mover_.reset();
        selected_producer_.reset();
        selected_aisle_.reset();
    }
    void forget_run() {
        forget_selection();
        trails_.clear();
    }

    bool camera_locked() const { return camera_locked_; }
    void toggle_camera_lock() { camera_locked_ = !camera_locked_; }

    void fit_later() { fit_pending_ = true; }
    void frame_scene() {
        fit_later();
        camera_locked_ = false;
    }
    void frame_scene_now(kinetra::Camera2D &camera, Vec2 floor, kinetra::SceneView view = {},
                         float tallest = 0);
    void update_camera(kinetra::Camera2D &camera, Vec2 floor, kinetra::SceneView view = {},
                       float tallest = 0);
    void move_camera(kinetra::Camera2D &camera, float wheel_steps, Vec2 drag, Vec2 pointer = {},
                     kinetra::SceneView view = {});
    void follow_selected(kinetra::Camera2D &camera, const Simulation &simulation) const;
    kinetra::ZoomControl &zoom() { return zoom_; }

    kinetra::AidedBodies aided_movers(bool debug_mode) const;
    static constexpr double trail_seconds = 3;
    const kinetra::Trail *trail(std::size_t index) const {
        return index < trails_.size() && trails_[index] ? &*trails_[index] : nullptr;
    }
    void update_trails(const Simulation &simulation, bool debug_mode);

  private:
    ViewLayers layers_{starting_layers};
    std::optional<std::size_t> selected_mover_, selected_producer_;
    std::optional<int> selected_aisle_;
    bool camera_locked_{};
    bool fit_pending_{};
    kinetra::ZoomControl zoom_;
    std::vector<std::optional<kinetra::Trail>> trails_;
};
}
