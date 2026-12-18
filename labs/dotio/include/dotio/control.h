#pragma once
// Dotio under the agent channel (SMB-M87/Kinetra#425): a run without a window that a program
// drives through kinetra::ControlInterpreter, and the one syntax of the object that `--inspect`
// and the channel's `inspect` name. Headless.

#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_steer.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace dotio {

/// An enemy's pool slot and the lifetime in it, `SLOT-GENERATION`, as `--inspect` and the
/// channel's `inspect` name it.
struct InspectedEnemy {
    std::size_t slot{};
    std::uint64_t generation{};
};

/// The enemy that `object` names. Throws std::invalid_argument for other text.
inline InspectedEnemy inspected_enemy(std::string_view object) {
    const auto dash = object.find('-');
    if (dash == std::string_view::npos)
        throw std::invalid_argument("Expected the enemy's slot and generation");
    const auto number = [](std::string_view text, auto zero) {
        return kinetra_lab::number_argument<decltype(zero)>(text,
                                                            "Invalid numeric argument: " + std::string(text));
    };
    return {number(object.substr(0, dash), std::size_t{}), number(object.substr(dash + 1), std::uint64_t{})};
}

/// A Dotio run without a window that the agent channel drives: the application and a camera.
/// One frame() runs the ticks its TimeControl lets it. It takes no input: the keys and the
/// pointer become commands in the presentation layer (dotio::read_commands), so a run without a
/// window moves no player.
class ControlledRun {
  public:
    /// The run of `seed` at `difficulty`. Writes its menu changes as swap records and each
    /// command to `log`, when given, which must outlive the run.
    ControlledRun(std::uint32_t seed, Difficulty difficulty, kinetra::Log *log = nullptr)
        : application_(seed, difficulty), log_(log) {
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

    /// What the channel steers: Dotio's debug menu as it stands, Application::time(), the ticks
    /// run, an enemy by slot and generation (inspected_enemy), and the log.
    kinetra::ControlTarget target() {
        return {.rows =
                    [this] {
                        auto rows = application_.debug_entries();
                        if (log_)
                            kinetra::log_swaps(rows, *log_);
                        return rows;
                    },
                .time = &application_.time(),
                .tick = [this] { return ticks_; },
                .inspect =
                    [this](std::string_view object) {
                        const auto enemy = inspected_enemy(object);
                        return application_.inspect_enemy(enemy.slot, enemy.generation);
                    },
                .log = log_,
                .quit = [this] { quit_ = true; }};
    }

    /// One frame of real time (Application::tick_seconds) without commands.
    void frame() {
        application_.advance(Application::tick_seconds, {}, camera_);
        ticks_ += application_.ticks_run();
        if (log_)
            log_->set_time({ticks_, 0});
    }

  private:
    Application application_;
    kinetra::Camera2D camera_{};
    kinetra::Log *log_{};
    std::uint64_t ticks_{};
    bool quit_{};
};

} // namespace dotio
