#pragma once
// Demo under the agent channel (SMB-M87/Kinetra#425): a run without a window that a program
// drives through kinetra::ControlInterpreter, and the one syntax of the object that `--inspect`
// and the channel's `inspect` name. Headless.

#include "demo/application.h"
#include "demo/debug/choices.h"
#include "demo/debug/menu.h"
#include "demo/input/commands.h"
#include "demo/input/mapping.h"
#include "demo/world/inspector.h"
#include "demo/zoom.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_steer.h>
#include <kinetra/view/synthetic_input.h>

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace demo {

/// The home of the agent that `object` names, `X,Y` in world units, as `--inspect X,Y` and the
/// channel's `inspect X,Y` take it. Throws std::invalid_argument for other text.
inline kinetra::Vec2 inspected_home(std::string_view object) {
    const auto comma = object.find(',');
    if (comma == std::string_view::npos)
        throw std::invalid_argument("Expected the agent's home coordinates X,Y");
    const auto coordinate = [](std::string_view text) {
        return kinetra_lab::number_argument<float>(text, "Invalid numeric argument: " + std::string(text));
    };
    const kinetra::Vec2 home{coordinate(object.substr(0, comma)), coordinate(object.substr(comma + 1))};
    if (!kinetra::finite(home))
        throw std::invalid_argument("Expected finite home coordinates");
    return home;
}

/// A Demo run without a window that the agent channel drives: the application and its debug
/// choices, a camera, and a scripted keyboard and mouse whose frames become the frame's
/// commands as a window's would. One frame() runs the ticks its TimeControl lets it.
class ControlledRun {
  public:
    /// The run of `scenario` from `seed`, with Demo's starting agents. Writes its menu changes
    /// as swap records and each command to `log`, when given, which must outlive the run.
    ControlledRun(std::uint32_t seed, Scenario scenario, kinetra::Log *log = nullptr)
        : application_(default_agent_count, seed, scenario), log_(log) {
        camera_.pixels_per_unit = initial_zoom;
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    Application &application() { return application_; }
    /// The ticks run since the start.
    std::uint64_t ticks() const { return ticks_; }
    /// Whether the channel's `quit` came.
    bool quit() const { return quit_; }
    /// The same, as a flag a loop watches (kinetra_lab::run_controlled).
    const bool &quit_flag() const { return quit_; }

    /// What the channel steers: Demo's debug menu as it stands, Application::time(), the ticks
    /// run, the agent at a home (inspected_home), the scripted input, and the log.
    kinetra::ControlTarget target() {
        return {.rows =
                    [this] {
                        auto rows = debug_menu(application_, choices_);
                        if (log_)
                            kinetra::log_swaps(rows, *log_);
                        return rows;
                    },
                .time = &application_.time(),
                .tick = [this] { return ticks_; },
                .inspect =
                    [this](std::string_view object) {
                        return inspect_agent(application_.simulation(), inspected_home(object));
                    },
                .input = &input_,
                .log = log_,
                .quit = [this] { quit_ = true; }};
    }

    /// One frame of real time (tick_seconds): the scripted input's frame becomes the commands,
    /// the debug choices complete them, and the application advances.
    void frame() {
        const auto input = input_.next_frame();
        auto commands = read_commands(input);
        choices_.apply(commands, false, false, input.wheel);
        application_.advance(tick_seconds, commands, camera_);
        ticks_ += application_.ticks_run();
        choices_.zoom.observe(camera_);
        if (log_)
            log_->set_time({ticks_, 0});
    }

  private:
    Application application_;
    DebugChoices choices_{};
    kinetra::Camera2D camera_{};
    kinetra::SyntheticInput input_{};
    kinetra::Log *log_{};
    std::uint64_t ticks_{};
    bool quit_{};
};

} // namespace demo
