#pragma once
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/controller_menu.h"
#include "i4sim/control/picking.h"
#include "i4sim/control/view_control.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/trail.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim {
enum class FactoryAction {
    restart,
    workload,
    fit,
    slower,
    faster,
    shift,
    hold,
    grid,
    reservations,
    paths,
    forces,
    borders,
    detection,
    report,
    disrupt,
    compare,
    rush,
    count
};
using FactoryActions = kinetra::Actions<FactoryAction>;
const kinetra::Bindings<FactoryAction> &bindings();

struct PanelState {
    bool pointer_captured{};
    bool debug_mode{true};
    bool world_drag{};
    bool start_button{true};
};

kinetra::Aabb start_button(Vec2 viewport);

inline constexpr float mouse_pick_pixels = 12;

std::string goal_rejection_message(GoalRejection rejection);

class FactoryController {
  public:
    FactoryController(std::uint32_t seed, bool running, unsigned updates_per_second);
    FactoryController(const FactoryController &) = delete;
    FactoryController &operator=(const FactoryController &) = delete;

    bool load(const std::filesystem::path &path);
    bool run(const Blueprint &blueprint);
    std::shared_ptr<const Simulation> set_aside() { return blueprint_.set_aside(); }
    void drop_aside() { blueprint_.drop_aside(); }
    bool continue_with(Blueprint floor);
    bool loaded() const { return blueprint_.loaded(); }
    const Simulation &simulation() const { return blueprint_.simulation(); }
    const BlueprintSession &blueprint() const { return blueprint_; }
    void restart();
    void fit_later() { view_.fit_later(); }
    void record_events(bool on) { blueprint_.simulation().record_events(on); }
    void clear_events() { blueprint_.simulation().clear_events(); }
    std::string_view description() const { return blueprint_.description(); }
    bool awaiting_start() const { return blueprint_.awaiting_start(); }

    const ViewLayers &layers() const { return view_.layers(); }
    std::optional<std::size_t> selected_mover() const { return view_.selected_mover(); }
    void clear_selected_mover() { view_.clear_selected_mover(); }
    bool camera_locked() const { return view_.camera_locked(); }
    void toggle_camera_lock() { view_.toggle_camera_lock(); }
    static constexpr double trail_seconds = ViewControl::trail_seconds;
    const kinetra::Trail *trail(std::size_t index) const { return view_.trail(index); }
    std::optional<std::size_t> selected_producer() const { return view_.selected_producer(); }
    std::optional<Disruption> selected_disruption() const;
    std::optional<Disruption> selected_rush() const;
    std::vector<Disruption> selected_disruptions() const;
    std::optional<int> selected_aisle() const { return view_.selected_aisle(); }
    bool disrupt(Disruption disruption);

    const std::string &message() const { return blueprint_.message(); }
    std::uint64_t message_revision() const { return blueprint_.message_revision(); }
    void report_error(const std::string &message) { blueprint_.report_error(message); }
    void show_for_a_while(std::string message) { blueprint_.show_for_a_while(std::move(message)); }
    void clear_message() { blueprint_.clear_message(); }

    bool begin_frame(double elapsed);
    void close_later() { blueprint_.close_later(); }
    void suspend(bool open) { blueprint_.suspend(open); }
    kinetra::TimeControl &time() { return blueprint_.time(); }
    const kinetra::TimeControl &time() const { return blueprint_.time(); }
    std::vector<kinetra::DebugEntry> menu(const LayerColors &colors = {});
    void limit_ticks(std::uint64_t ticks) { blueprint_.limit_ticks(ticks); }
    kinetra::FrameRateSetting &frame_rate() { return menu_.frame_rate(); }
    void handle_input(double elapsed, const FactoryActions &actions, kinetra::Camera2D &camera,
                      PanelState panels, kinetra::SceneView view = {},
                      std::optional<kinetra::SceneView> settled = {});
    void handle_input(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                      PanelState panels, kinetra::SceneView view = {});
    void update_camera(kinetra::Camera2D &camera, kinetra::SceneView settled = {});
    bool run_frame(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                   PanelState panels = {}, kinetra::SceneView view = {});

  private:
    friend struct test::SessionAccess;

    bool show_from_the_start(bool loaded);
    float tallest_solid() const;
    void handle_keys(const FactoryActions &actions, kinetra::Camera2D &camera, kinetra::SceneView settled);
    void handle_pointer(const FactoryActions &actions, const kinetra::SceneCamera &eye, bool start_shown);
    void pick(Vec2 at, const kinetra::SceneCamera &eye, kinetra::Device device, bool toggle);

    BlueprintSession blueprint_;
    ViewControl view_;
    ControllerMenu menu_{blueprint_, view_};
    FactoryActions read_{};
    float density_{1};
};
}
