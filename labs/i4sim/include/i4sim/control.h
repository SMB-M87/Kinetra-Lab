#pragma once
// i4sim under the agent channel (SMB-M87/Kinetra#425): a factory without a window that a
// program drives through kinetra::ControlInterpreter, and the one syntax of the object that
// `--inspect` and the channel's `inspect` name. Headless.

#include "i4sim/controller.h"
#include "i4sim/simulation/inspector.h"
#include "i4sim/simulation/simulation.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_steer.h>
#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace i4sim {

/// The mover that `object` names among `simulation`'s fleet, as `--inspect` and the channel's
/// `inspect` take it: a mover's id, or else its index in the fleet. Throws
/// std::invalid_argument for an id no mover has, an index past the fleet, or a number too
/// large.
inline std::size_t inspected_mover(const Simulation &simulation, std::string_view object) {
    const auto &movers = simulation.fleet().movers;
    const auto found =
        std::find_if(movers.begin(), movers.end(), [&](const auto &m) { return m.definition.id == object; });
    if (found != movers.end())
        return static_cast<std::size_t>(found - movers.begin());
    if (!object.empty() && std::ranges::all_of(object, [](char c) { return c >= '0' && c <= '9'; })) {
        const auto index = kinetra_lab::number_argument<std::uint64_t>(object, "Invalid numeric argument");
        if (index >= movers.size())
            throw std::invalid_argument("Unknown mover index: " + std::string(object));
        return static_cast<std::size_t>(index);
    }
    throw std::invalid_argument("Unknown mover ID: " + std::string(object));
}

/// A factory without a window that the agent channel drives: a FactoryController with its
/// blueprint loaded and running, a camera, and a scripted keyboard and mouse whose frames the
/// controller reads as a window's (FactoryController::run_frame). One frame() lasts one tick at
/// the controller's UPS and runs the ticks its TimeControl lets it.
class ControlledRun {
  public:
    /// The factory of `blueprint` from `seed` at `updates_per_second`. Writes its menu changes as
    /// swap records and each command to `log`, when given, which must outlive the run. Throws
    /// std::runtime_error with the controller's message when the blueprint does not load.
    ControlledRun(const std::filesystem::path &blueprint, std::uint32_t seed, unsigned updates_per_second,
                  kinetra::Log *log = nullptr)
        : controller_(seed, true, updates_per_second), seconds_(1.0 / updates_per_second), log_(log) {
        if (!controller_.load(blueprint))
            throw std::runtime_error(controller_.message());
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    FactoryController &controller() { return controller_; }
    /// Whether the channel's `quit` came, or the blueprint closed.
    bool quit() const { return quit_; }
    /// The same, as a flag a loop watches (kinetra_lab::run_controlled).
    const bool &quit_flag() const { return quit_; }

    /// What the channel steers: i4sim's debug menu as it stands, the controller's time, the
    /// simulation's ticks, a mover by id or index (inspected_mover), the scripted input, and
    /// the log.
    kinetra::ControlTarget target() {
        return {.rows =
                    [this] {
                        auto rows = controller_.menu();
                        if (log_)
                            kinetra::log_swaps(rows, *log_);
                        return rows;
                    },
                .time = &controller_.time(),
                .tick = [this] { return controller_.simulation().ticks(); },
                .inspect = [this](std::string_view object) -> std::optional<kinetra::InspectorSnapshot> {
                    const auto &simulation = controller_.simulation();
                    return inspect_mover(simulation, inspected_mover(simulation, object));
                },
                .input = &input_,
                .log = log_,
                .quit = [this] { quit_ = true; }};
    }

    /// One frame of one tick's length: the controller's frame with the scripted input.
    void frame() {
        if (!controller_.run_frame(seconds_, input_.next_frame(), camera_) || !controller_.loaded())
            quit_ = true;
        else if (log_)
            log_->set_time({controller_.simulation().ticks(), 0});
    }

  private:
    FactoryController controller_;
    double seconds_;
    kinetra::Camera2D camera_{};
    kinetra::SyntheticInput input_{};
    kinetra::Log *log_{};
    bool quit_{};
};

} // namespace i4sim
