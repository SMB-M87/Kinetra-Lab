#pragma once
// Scripted driving of one Lab session for a capture: frames with fixed time steps, clicks on
// the overlays' rows, and frames written as PNG files.
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/session.h>
#include <kinetra/view/color_vision.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace demo {
class Application;
}
namespace dotio {
class Application;
}
namespace evo {
class Application;
}

namespace capture {
/// Seed of every captured session, so a refresh shows the same worlds.
inline constexpr std::uint32_t capture_seed = 42;
/// Tick rate of a captured i4sim blueprint: the session's default, which the showcase
/// measurement (showcase.h) shares.
inline constexpr unsigned i4sim_updates_per_second = 200;

/// Drives one session in a Runtime and writes what it draws.
///
/// Every step advances the session by `step_seconds` with the kinetra::Input of a
/// kinetra::SyntheticInput the stage holds, the same call the launcher makes once per frame,
/// so a capture shows the real session and every key or click acts once. The pointer stays
/// where the last click, point_at() or aim() put it; at the start it rests in the bottom-right
/// corner, away from every menu. A frame script holds keys and the button with hold() and
/// hold_button(); every other call releases them first, so it starts with nothing down. Not
/// copyable; borrows the Runtime, which must outlive the stage, and switches on its frame
/// read-back, from which it writes the pictures.
class Stage {
  public:
    /// Time one step advances a session, in seconds: a 60 Hz display, so the rate counters
    /// in the statistics read as in the real application.
    /// Steps per second: a 60 Hz display.
    static constexpr int steps_per_second = 60;
    static constexpr double step_seconds = 1.0 / steps_per_second;
    /// Steps per clip frame.
    static constexpr int steps_per_frame = 4;
    /// Frames per second a clip plays at: one clip frame per steps_per_frame steps.
    static constexpr int clip_fps = steps_per_second / steps_per_frame;
    static_assert(steps_per_second % steps_per_frame == 0, "a clip frame is a whole number of steps");
    /// The script of clip frame `frame` (counted from 0), called before the frame: it says
    /// where the pointer is (aim()) and what is down (hold(), hold_button()). A key or the
    /// button that goes down acts on the frame's first step only; what is down stays down
    /// for all its steps and later frames, until a script changes it.
    using FrameScript = std::function<void(int frame)>;

    /// A stage for scene `scene`, writing into the directory `output`, which must exist.
    Stage(kinetra::Runtime &runtime, std::filesystem::path output, std::string scene);
    /// Makes every picture the stage writes show what `vision` sees (simulate_vision in
    /// png.h); normal vision, the default, writes the frames as drawn.
    void set_color_vision(kinetra::ColorVision vision) { vision_ = vision; }
    Stage(const Stage &) = delete;
    Stage &operator=(const Stage &) = delete;

    /// Starts `variant` through the bundled launcher registration with capture_seed.
    /// `configuration` overrides the default scenario or difficulty when supplied.
    void start(launcher::Variant variant, std::optional<std::size_t> configuration = std::nullopt);
    /// Starts Dotio as the bundled launcher does, at the default difficulty with capture_seed,
    /// and keeps its application for dotio(), so a script can play against the world.
    void start_dotio();
    /// The application of the session start_dotio() started, for reading between steps; valid
    /// until the next start. Throws std::logic_error when the running session is not such one.
    dotio::Application &dotio();
    /// The application of the running Demo session, for reading between steps; valid until
    /// the next start. Throws std::logic_error when Demo does not run.
    const demo::Application &demo() const;
    /// The application of the running Evo session, for a script that brings a place of its
    /// world into view; valid until the next start. Throws std::logic_error when Evo does not
    /// run.
    evo::Application &evo();
    /// Starts i4sim with the blueprint file `blueprint` from the bundled catalog, paused, at
    /// i4sim_updates_per_second.
    /// `blueprint` is relative to the catalog directory.
    void start_i4sim(std::string_view blueprint);
    /// What the Lab session's last frame registered for explain mode, such as i4sim's after
    /// start_i4sim(). Throws std::logic_error when no Lab session runs.
    const kinetra::ui::ExplainRegistry &explained() const;
    /// The Lab session's status line (kinetra_lab::Session::status()), such as i4sim's
    /// `... | RUNNING`. Throws std::logic_error when no Lab session runs.
    std::string status();

    /// Releases what a frame script holds and advances the session one step.
    void step();
    /// Advances `count` steps without input or drawing.
    void steps(int count);
    /// Advances `seconds` of steps without input or drawing.
    void wait(double seconds);
    /// Advances `frames` clip frames with `script`, without drawing.
    void play(int frames, const FrameScript &script);
    /// Advances clip frames with `script`, without drawing, until `done()` holds or `limit`
    /// frames have passed; `done` is asked before every frame. Returns the frames advanced,
    /// so a recording can continue the count.
    int play_until(int limit, const FrameScript &script, const std::function<bool()> &done);
    /// For a frame script: holds exactly `keys` down from the next step on, pressing those
    /// that are up and releasing the others.
    void hold(std::initializer_list<kinetra::Key> keys);
    /// For a frame script: holds the left button down from the next step on, or releases it.
    /// Going down is a click.
    void hold_button(bool down);
    /// One step with `key` pressed and held; it is released before the next step.
    void press(kinetra::Key key);
    /// One step with the wheel turned `notches` notches (negative toward the user).
    void scroll(float notches);
    /// One step with Shift+Ctrl, the debug shortcut: it shows the debug menu and switches
    /// Debug Mode on when it was off, or hides a showing menu.
    void toggle_debug_menu();
    /// Moves the pointer to `point` (logical window pixels) and clicks there.
    void click(kinetra::Vec2 point);
    /// Moves the pointer to `point` and advances one step with it there.
    void point_at(kinetra::Vec2 point);
    /// Moves the pointer to `point` for the following steps, without advancing; for a
    /// frame script that aims or clicks somewhere else.
    void aim(kinetra::Vec2 point) { pointer_ = point; }
    /// Opens the settings panel with Ctrl, clicks the row labelled `label`
    /// (kinetra_lab::settings_row), and closes it again. Requires that no help section is
    /// expanded: the click takes its point from a panel with the same rows, collapsed.
    void toggle_setting(std::string_view label);
    /// Opens the settings panel with a tap of Ctrl, or closes an open one, and leaves it so.
    void open_settings();
    /// Clicks the row labelled `label` of the open settings panel; same layout requirement as
    /// toggle_setting(), with `actions` action rows before the help sections (such as Dotio's
    /// RESET HUD, dotio::settings_action_rows). Throws std::runtime_error when no settings row
    /// has that label.
    void click_setting(std::string_view label, std::size_t actions = 0);
    /// Clicks the first debug-menu row whose label is `label`, as the session lists its rows
    /// now, on its label. Throws std::runtime_error when no row has that label or the row is
    /// below the window (kinetra_lab::debug_row_point), and std::logic_error when the session lists no
    /// rows by label.
    void click_debug_label(std::string_view label);

    /// Draws the session and writes `<output>/<scene>.png`.
    void shot();
    /// Records a clip: frame `i` advances with `script(i)`, draws and is written as
    /// `<output>/<scene>/frame-NNNN.png`, counted from 1. Also writes
    /// `<output>/<scene>/framerate`, holding clip_fps, for the GIF encoder.
    void record(int frames, const FrameScript &script);
    /// Writes the frame the Runtime presented last as `<output>/<scene>.png`, for scenes
    /// that draw without a session.
    void write_frame() const;

    /// Where a clip of this scene writes its frames: `<output>/<scene>`.
    std::filesystem::path clip_directory() const { return output_ / scene_; }
    /// Size of the window in logical pixels.
    kinetra::Vec2 viewport() const { return runtime_.camera.viewport; }
    /// The Runtime, for scenes that draw without a session.
    kinetra::Runtime &runtime() { return runtime_; }
    /// Draws the session's frame without writing a picture, for a check that reads the
    /// Runtime's pixels (the flash check of calm mode).
    void render();

  private:
    kinetra::Session &session();
    /// Advances the session one step with the device's next frame, the pointer at pointer_.
    void advance();
    /// Advances one clip frame: `script(frame)`, then steps_per_frame steps.
    void advance_frame(const FrameScript &script, int frame);
    /// Releases every key and the button that a frame script holds.
    void release();
    /// What is down now, read from a copy of the device, so no event is consumed.
    kinetra::Input state() const;
    /// Where a click acts on the settings row labelled `label` of the collapsed panel, in
    /// logical window pixels, with `actions` action rows before the help sections.
    kinetra::Vec2 settings_point(std::string_view label, std::size_t actions = 0) const;
    void save(const std::filesystem::path &path) const;

    kinetra::Runtime &runtime_;
    std::filesystem::path output_;
    std::string scene_;
    std::unique_ptr<kinetra::Session> session_;
    /// The application inside session_ after start_dotio(); null for every other session.
    dotio::Application *dotio_{};
    /// The keyboard, button and wheel of every step.
    kinetra::SyntheticInput input_;
    kinetra::Vec2 pointer_;
    kinetra::ColorVision vision_{kinetra::ColorVision::normal};
};

/// The launcher's options of every capture and of the tour: capture_seed, and a MemoryStore
/// for the run's store, so a person's saved data never changes a picture.
launcher::Options capture_options();

/// The applications' menu entries as the bundled launcher builds them, for the launcher
/// pages.
std::vector<kinetra::LaunchChoice> launcher_choices();

/// Makes a session the stage or the tour just started run every tick that falls due
/// (kinetra_lab::Session::run_every_due_tick()), so it draws the same on every run however
/// long its ticks take on this machine. A session of no Lab application, or none, is left as
/// it is.
void run_every_due_tick(kinetra::Session *session);
} // namespace capture
