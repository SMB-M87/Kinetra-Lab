#pragma once

#include "demo/debug/trails.h"
#include "demo/frame/snapshots.h"
#include "demo/input/commands.h"
#include "demo/simulation.h"
#include "demo/world/tuning.h"
#include "demo/zoom.h"
#include <kinetra/simulation/clock.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/trail.h>

#include <string>
#include <string_view>
#include <vector>

namespace demo {

/// Orders one frame of a sandbox session without a window or renderer: the frame's commands,
/// the camera and its lock, a click, the fixed ticks at the UPS, the pause and the gravity
/// choice, as Dotio's application orders its frames. What drawing keeps of a frame is apart:
/// the poses around the last tick (TickSnapshots) and the trails of the AIDS layer
/// (AidTrails). The caller supplies elapsed time, intent and the current logical camera
/// viewport, including on paused frames. Not thread-safe.
class Application {
  public:
    /// Terrain uses `agent_count` initial agents (0 to 300) and a procedural layout from
    /// `seed`. An authored scenario sets its own layout and population.
    /// Throws std::invalid_argument for another count, and std::runtime_error when the
    /// agents cannot all be placed clear of each other and of terrain.
    Application(int agent_count, std::uint32_t seed, Scenario scenario = Scenario::terrain);
    /// A scene file's `layout`, shown as `name` (Simulation's constructor of a layout). With
    /// GRAVITY's props, gravity is chosen and the shapes fall without Debug Mode, as in Gravity.
    Application(std::uint32_t seed, const SceneLayout &layout, std::string name);
    /// Applies one frame of intent, then runs the fixed ticks that `elapsed` seconds are
    /// worth at `commands.ups` times time()'s speed, at most `commands.tick_limit`; none while
    /// time() is paused, except one for its queued step. Throws std::invalid_argument, before
    /// anything changes, for a UPS of zero.
    void advance(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera);
    /// The simulation, for drawing and inspection.
    const Simulation &simulation() const { return simulation_; }
    /// The simulation's motion and wander values, for a debug menu to change between frames.
    /// The next tick throws std::invalid_argument for values that validate() rejects.
    Tuning &tuning() { return simulation_.tuning(); }
    /// Read-only access to the simulation's motion and wander values.
    const Tuning &tuning() const { return simulation_.tuning(); }
    /// The systems of the simulation's tick, for the debug menu's SYSTEMS rows and tests
    /// (Simulation::tick_pipeline()).
    Simulation::TickPipeline &tick_pipeline() { return simulation_.tick_pipeline(); }
    /// The labels of the systems of tick_systems that are off, in tick order; empty while every
    /// one runs. The summary (status_text) and the `--inspect` trace name them.
    std::vector<std::string_view> systems_off() const {
        return kinetra::systems_off(simulation_.tick_pipeline(), tick_systems);
    }
    /// Whether gravity is chosen: the debug menu's GRAVITY, which starts on in Gravity alone.
    /// The one store of it: advance() gives the world the Demo's falling gravity while it is
    /// chosen, in Gravity always and in every other scenario only in Debug Mode
    /// (FrameCommands::debug), and no gravity otherwise.
    bool gravity() const { return gravity_; }
    /// Chooses gravity on or off; the next advance() gives it to the world.
    void set_gravity(bool chosen) { gravity_ = chosen; }
    /// The run's time: the pause, a queued single tick and the slow-motion speed, which the
    /// time keys, the toolbar's buttons, the debug menu's RUNNING and SINGLE TICK rows and the
    /// settings panel's pause all write. The next advance() reads it.
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    /// Whether the simulation is paused; a paused simulation still streams and follows the camera.
    bool paused() const { return time_.paused(); }
    /// Outcome of the most recent pointer action.
    ActionResult last_action() const { return last_action_; }
    /// How long a trail of the AIDS layer is, in simulated seconds.
    static constexpr double trail_seconds = 3;
    /// Whether the camera lock is on: the inspector's check LOCKED, which lasts for the
    /// session. FrameCommands::toggle_lock turns it over.
    bool camera_locked() const { return camera_locked_; }
    /// The body the camera is centered on in this frame: the selected agent while the lock is
    /// on and the ghost camera off; empty otherwise, when the camera follows the player.
    std::optional<kinetra::BodyHandle> camera_target() const { return camera_target_; }
    /// Where body `body` was drawn in the last `trail_seconds` of simulated time, while the
    /// AIDS layer keeps trails for it: the selected agent, or every steered body. Null for
    /// another body. Valid until the next advance().
    const kinetra::Trail *trail(kinetra::BodyHandle body) const;
    /// Ticks run since the start.
    std::uint64_t ticks_total() const { return ticks_total_; }
    /// Ticks the last advance() ran, for the session's tick budget and UPS counter.
    std::uint64_t ticks_run() const { return run_.ticks(); }
    /// Pose of world body `body` for drawing: between its states before and after the last
    /// fixed tick, by how much of the next tick has accumulated, so motion stays even when
    /// frames run different numbers of ticks. A body that changed since that tick (a
    /// teleport, or a removal that moved it to another index) or a paused simulation shows its
    /// exact state. Throws std::out_of_range for a handle that names no body.
    Pose presented_pose(kinetra::BodyHandle body) const;

    // The snapshot (SMB-M87/Kinetra#426, demo/snapshot.h).

    /// A hash of what decides how the scene goes on: the ticks since the start, the origin,
    /// gravity, the selected agent, and the place, motion and turn of every mover
    /// (kinetra::Fingerprint). Equal for two applications that ran alike, and for one and the
    /// application restored() makes of what it store()d.
    std::uint64_t fingerprint() const;
    /// Writes the scene as its recipe and its journal: the scenario, agent count and seed, or
    /// the seed, name and layout of a scene file; then every frame of advance() with its ticks,
    /// camera and commands, and each change of the tuning, the systems and gravity between
    /// frames. Text, every number exact; begins with the line `demo-journal 1`. What only
    /// shows (the poses, the trails) is not stored.
    void store(std::ostream &out) const;
    /// The application store() wrote: a new scene of its recipe given its journal again, so it
    /// stands where the stored one stood; behind a pointer, as the scene is large. Costs as much
    /// as the stored run did. Throws std::runtime_error that says what is wrong for anything that
    /// is not such a journal.
    static std::unique_ptr<Application> restored(std::istream &in);

  private:
    /// The world part of advance(): one frame of `commands` with `steps` ticks; `fresh` starts
    /// the drawn poses from the current state. What restored() runs again for each frame.
    void play(double elapsed, std::uint64_t steps, const FrameCommands &commands, kinetra::Camera2D &camera,
              bool fresh);
    /// Adds to the journal what changed between frames since it last named it: the tuning,
    /// the systems switched off and gravity.
    void journal_changes();
    /// Adds a frame of advance() to the journal.
    void journal_frame(double elapsed, std::uint64_t steps, const FrameCommands &commands,
                       const kinetra::Camera2D &camera);
    /// Starts the journal of store() with `recipe`, the line(s) that build this scene again.
    void start_journal(std::string recipe);
    /// The journal of store(): the recipe line(s), its lines since, and what they last named.
    std::string recipe_;
    std::vector<std::string> journal_;
    std::string journaled_tuning_;
    std::vector<bool> journaled_systems_;
    bool journaled_gravity_{};
    Simulation simulation_;
    /// The ticks of each frame: the UPS times time_'s speed, the pause and a single step.
    kinetra::RunClock run_{double(real_time_ups)};
    kinetra::TimeControl time_;
    bool gravity_{};
    /// Whether chosen gravity acts without Debug Mode: in Gravity and a scene file with its props.
    bool falls_alone_{};
    ActionResult last_action_{};
    /// Every world body's pose before and after the last tick; presentation only.
    TickSnapshots snapshots_;
    /// Ticks run since the start, for the trails' simulated time.
    std::uint64_t ticks_total_{};
    bool camera_locked_{};
    std::optional<kinetra::BodyHandle> camera_target_;
    /// The trails of the AIDS layer.
    AidTrails trails_{trail_seconds};
    /// Adds this frame's drawn positions to the trails of the bodies that `commands` aids,
    /// and forgets the others.
    void update_trails(const FrameCommands &commands);
    /// Sets camera_target_ to the selected agent while the lock is on and the ghost camera
    /// (`ghost`, in Debug Mode) off, and lets the simulation follow the player only while
    /// neither the ghost camera nor a target moves the camera.
    void choose_camera_target(bool ghost);
    /// Places the camera on the player, or on camera_target_ while there is one.
    void place_camera(kinetra::Camera2D &camera) const;
    /// Streams the simulation around `camera` (Simulation::stream()). When that moved the
    /// simulation's origin (a floating origin), moves the
    /// camera with every other position, so that a ghost camera keeps looking at the same
    /// world, and starts the drawn poses and the trails afresh, whose points lie in the frame
    /// before.
    void stream(kinetra::Camera2D &camera);

    /// Takes the frame's lock toggle, what the simulation records, and gravity.
    void apply_actions(const FrameCommands &commands);
    /// Gives the world the gravity that gravity_ and `debug_mode` decide (gravity()).
    void apply_gravity(bool debug_mode);
    /// Runs `steps` fixed ticks with the frame's held controls (none for the player while the
    /// ghost camera is on), and records every body's pose around the last of them, for
    /// presented_pose().
    void run_ticks(std::uint64_t steps, const FrameCommands &commands);
    /// Zooms, pans the ghost camera by real time, places the camera and keeps it in range.
    void update_camera(double elapsed, const FrameCommands &commands, kinetra::Camera2D &camera);
    /// Applies a click that reaches the world (a teleport only with the ghost camera, which
    /// turns every other click but clear_selection into one) at its world point under `camera`.
    void apply_pointer(const PointerCommand &command, const kinetra::Camera2D &camera);
};

} // namespace demo
