#pragma once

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

inline constexpr std::string_view record_kind = "demo";
inline constexpr std::uint32_t record_version = 1;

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

class ControlledRun {
  public:
    ControlledRun(std::uint32_t seed, Scenario scenario, kinetra::Log *log = nullptr)
        : application_(default_agent_count, seed, scenario), log_(log) {
        camera_.pixels_per_unit = initial_zoom;
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    Application &application() { return application_; }
    kinetra::TimeControl &time() { return application_.time(); }
    std::uint64_t ticks() const { return ticks_; }
    std::uint64_t fingerprint() const { return application_.simulation().fingerprint(); }
    bool quit() const { return quit_; }
    const bool &quit_flag() const { return quit_; }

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

}
