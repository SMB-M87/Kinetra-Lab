#pragma once

#include "demo/debug/trails.h"
#include "demo/frame/snapshots.h"
#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/world/tuning.h"
#include "demo/zoom.h"
#include <kinetra/simulation/clock.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/trail.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace demo {

class Application {
  public:
    Application(int agent_count, std::uint32_t seed, Scenario scenario = Scenario::terrain);
    Application(std::uint32_t seed, const SceneLayout &layout, std::string name);
    void advance(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera,
                 kinetra::SceneView view = {});
    const Simulation &simulation() const { return simulation_; }
    Tuning &tuning() { return simulation_.tuning(); }
    const Tuning &tuning() const { return simulation_.tuning(); }
    Simulation::TickPipeline &tick_pipeline() { return simulation_.tick_pipeline(); }
    std::vector<std::string_view> systems_off() const {
        return kinetra::systems_off(simulation_.tick_pipeline(), tick_systems);
    }
    bool gravity() const { return gravity_; }
    void set_gravity(bool chosen) { gravity_ = chosen; }
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    bool paused() const { return time_.paused(); }
    ActionResult last_action() const { return last_action_; }
    std::uint64_t actions() const { return actions_; }
    kinetra::Vec2 action_at() const { return action_at_; }
    std::uint32_t seed() const { return seed_; }
    static constexpr double trail_seconds = 3;
    bool camera_locked() const { return camera_locked_; }
    std::optional<kinetra::BodyHandle> camera_target() const { return camera_target_; }
    const kinetra::Trail *trail(kinetra::BodyHandle body) const;
    std::uint64_t ticks_run() const { return run_.ticks(); }
    Pose presented_pose(kinetra::BodyHandle body) const;

  private:
    std::uint32_t seed_;
    Simulation simulation_;
    kinetra::RunClock run_{double(real_time_ups)};
    kinetra::TimeControl time_;
    bool gravity_{};
    bool falls_alone_{};
    ActionResult last_action_{};
    std::uint64_t actions_{};
    kinetra::Vec2 action_at_{};
    TickSnapshots snapshots_;
    std::uint64_t ticks_total_{};
    bool camera_locked_{};
    std::optional<kinetra::BodyHandle> camera_target_;
    AidTrails trails_{trail_seconds};
    void update_trails(const FrameCommands &commands);
    void choose_camera_target(bool ghost);
    void place_camera(kinetra::Camera2D &camera) const;
    void stream(kinetra::Camera2D &camera, const kinetra::SceneView &view);

    void apply_actions(const FrameCommands &commands);
    void apply_gravity(bool debug_mode);
    void run_ticks(std::uint64_t steps, const FrameCommands &commands);
    void update_camera(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera);
    void apply_pointer(const PointerCommand &command, const kinetra::SceneCamera &eye);
    bool select_agent(const kinetra::SceneCamera &eye, kinetra::Vec2 pixel);
    void report(ActionResult result, kinetra::Vec2 at);
};

}
