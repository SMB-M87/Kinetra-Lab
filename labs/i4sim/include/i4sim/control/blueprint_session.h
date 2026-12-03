#pragma once
// The loaded blueprint of an i4sim session and the run of its simulation: loading, closing,
// restarting and replaying a scene, the wait for RUN, pausing for a panel, the tick rate and
// step, and the operator's message. Headless, so these rules are tested without a window.
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/simulation.h"

#include "kinetra_lab/debug.h"
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/modal_pause.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim {
namespace test {
struct SessionAccess;
}

/// Owns the simulation of the loaded blueprint, with its scenario, and runs it.
///
/// It starts without a blueprint. load() gives it one; close_later() or a scene that cannot
/// be replayed takes it away again. Every call that reads or commands the simulation requires
/// loaded(); without a blueprint such a call is a precondition violation. load(), restart()
/// and a replay in advance() replace the simulation, and a close removes it, so whatever
/// indexes its movers or producers (the view's selection) is forgotten by the caller then.
/// Not thread-safe. Not copyable or movable, because menu entries refer to it.
class BlueprintSession {
  public:
    /// Bounds of the update rate, in ticks per wall-clock second: Lab's limits of a UPS row.
    static constexpr unsigned slowest_update_rate = unsigned(kinetra_lab::slowest_ups),
                              fastest_update_rate = unsigned(kinetra_lab::fastest_ups);
    static_assert(fastest_update_rate <= most_updates_per_second);

    /// `seed` seeds every simulation it builds. `running` starts every loaded blueprint
    /// unpaused; without it only a blueprint with a scenario section (a showcase scene) starts
    /// so. `updates_per_second` is the tick rate of a loaded blueprint. Throws
    /// std::invalid_argument for a rate outside slowest_update_rate..fastest_update_rate.
    BlueprintSession(std::uint32_t seed, bool running, unsigned updates_per_second);
    BlueprintSession(const BlueprintSession &) = delete;
    BlueprintSession &operator=(const BlueprintSession &) = delete;

    /// Loads the blueprint at `path` with its scenario section, if it has one, and replaces
    /// the loaded blueprint. The new simulation runs when the session was built running or the
    /// blueprint has a scenario, and otherwise is paused and awaits its start; the message is
    /// cleared and a close that close_later() requested for the old blueprint is dropped. On
    /// failure nothing changes except the message: report_error() gets the path and the cause,
    /// and the function returns false.
    bool load(const std::filesystem::path &path);
    /// Whether a blueprint is loaded.
    bool loaded() const { return simulation_.has_value(); }
    /// The simulation of the loaded blueprint. The reference is valid until the next load(),
    /// begin_frame(), restart() or advance().
    const Simulation &simulation() const { return *simulation_; }
    /// The same simulation, for commands that leave its run state alone (the workload, a
    /// goal, a hold, the diagnosis, the tick rate, a single tick). Running and pausing go
    /// through toggle_pause() and suspend(), which keep awaiting_start().
    Simulation &simulation() { return *simulation_; }
    /// The scenario's description line; empty without a scenario or a description.
    std::string_view description() const;
    /// Whether the blueprint waits for its first run: a load() or a restart() left it paused
    /// and it has not run since. toggle_pause() ends the wait. A finished simulation, which
    /// nothing starts again, does not wait.
    bool awaiting_start() const { return awaiting_start_ && simulation_->state() == RunState::paused; }

    /// The message for the operator; empty for none. A message shown for_a_while() expires
    /// after four seconds of begin_frame() time.
    const std::string &message() const { return message_; }
    /// Shows `message` until a load, a restart or a command replaces or clears it, and
    /// writes it to standard error.
    void report_error(const std::string &message);
    /// Removes the message.
    void clear_message();
    /// Shows `message` for four seconds, as a rejected command does.
    void show_for_a_while(std::string message);

    /// Starts a frame: closes the blueprint on request and ages a transient message by
    /// `elapsed` seconds. Returns whether a blueprint remains loaded.
    bool begin_frame(double elapsed);
    /// Closes the blueprint at the next begin_frame(), so the frame that asked still finishes
    /// with its simulation. Without a blueprint, or when a load() comes first, nothing closes.
    void close_later() { close_requested_ = true; }
    /// Pauses the simulation while a modal panel is `open` and restores the run state it had
    /// when the panel closes (kinetra::ModalPause). Call once per frame.
    void suspend(bool open);
    /// Pauses a running simulation and runs a paused one; running ends the wait for a start.
    /// A finished simulation ignores it and stays finished.
    void toggle_pause();
    /// The R key: builds the blueprint anew with the current tick rate, motion settings and
    /// motion systems switched off (Simulation::switch_system); a scene's replay keeps them
    /// too.
    /// A scene replays its goals and runs; any other blueprint waits paused for its start. A
    /// scene that cannot be replayed closes the blueprint and reports the cause.
    void restart();
    /// Advances the simulation by `elapsed` seconds, at most the ticks limit_ticks() allowed,
    /// and replays a scene with `ScenarioRepeat::restart` once its movers have stood still for
    /// the pause (RestartTimer), keeping its run state; a replay that fails closes the
    /// blueprint and reports the cause. Returns whether it replayed (or tried to).
    bool advance(double elapsed);
    /// The most ticks the next advance() may run; a longer backlog is dropped.
    /// default_tick_limit until set.
    void limit_ticks(std::uint64_t ticks) { tick_limit_ = ticks; }
    /// Halves the tick rate, down to slowest_update_rate.
    void halve_update_rate();
    /// Doubles the tick rate, up to fastest_update_rate.
    void double_update_rate();
    /// Sets the step to `steps_per_second` with the rest of `settings`, and scales the tick
    /// rate by the same factor within its bounds, so the factory plays at the same speed on
    /// screen. Shows a message and changes nothing when the simulation refuses the settings.
    void change_step(MotionSettings settings, unsigned steps_per_second);
    /// The menu's way to the motion settings: a copy from the simulation, and a changed copy
    /// back through Simulation::configure_motion(), with the simulation's message when it
    /// refuses one. The setter refers to this session.
    kinetra::DebugSetter<MotionSettings> motion_setter();

  private:
    /// Tests plant a scene that cannot be replayed, which no blueprint that loads makes.
    friend struct test::SessionAccess;

    void close();
    /// Builds the blueprint anew and runs it when `running`. Leaves awaiting_start() false;
    /// restart() sets it for a blueprint it restarted paused.
    void rebuild(bool running);
    /// Replays a restarting scene when its RestartTimer says so; see advance().
    bool restart_when_due();

    std::uint32_t seed_;
    bool start_running_;
    /// Set while a simulation that a load or a restart left paused has not run yet.
    bool awaiting_start_{};
    unsigned updates_per_second_;
    std::uint64_t tick_limit_{default_tick_limit};
    std::optional<Simulation> simulation_;
    /// Setup of the loaded blueprint; R replays it.
    std::optional<Scenario> scenario_;
    /// When a restarting scene starts again; replaced with every new simulation.
    RestartTimer restart_timer_;
    std::string message_;
    /// Seconds until the message expires; zero for a message that stays.
    double message_remaining_{};
    /// Set by close_later(); the next begin_frame() closes the blueprint.
    bool close_requested_{};
    kinetra::ModalPause modal_pause_;
};
} // namespace i4sim
