#pragma once

#include "i4sim/blueprint/scenario.h"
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
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace i4sim {

inline constexpr std::string_view record_kind = "i4sim";
inline constexpr std::uint32_t record_version = 1;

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

class ControlledRun {
  public:
    ControlledRun(const std::filesystem::path &blueprint, std::uint32_t seed, unsigned updates_per_second,
                  kinetra::Log *log = nullptr)
        : controller_(seed, true, updates_per_second), seconds_(1.0 / updates_per_second), log_(log) {
        if (!controller_.load(blueprint))
            throw std::runtime_error(controller_.message());
        simulation_ticks_ = controller_.simulation().ticks();
        ticks_ = simulation_ticks_;
        fingerprint_ = controller_.simulation().fingerprint();
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    FactoryController &controller() { return controller_; }
    kinetra::TimeControl &time() { return controller_.time(); }
    std::uint64_t ticks() const { return ticks_; }
    std::uint64_t fingerprint() const { return fingerprint_; }
    bool quit() const { return quit_; }
    const bool &quit_flag() const { return quit_; }

    kinetra::ControlTarget target() {
        return {
            .rows =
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
            .quit = [this] { quit_ = true; },
            .commands = {{"disrupt", [this](std::span<const std::string_view> words) { disrupt(words); }}}};
    }

    void frame() {
        if (!controller_.run_frame(seconds_, input_.next_frame(), camera_) || !controller_.loaded()) {
            quit_ = true;
            return;
        }
        const auto &simulation = controller_.simulation();
        const auto now = simulation.ticks();
        ticks_ += now >= simulation_ticks_ ? now - simulation_ticks_ : now;
        simulation_ticks_ = now;
        fingerprint_ = simulation.fingerprint();
        if (log_)
            log_->set_time({now, 0});
    }

  private:
    void disrupt(std::span<const std::string_view> words) {
        constexpr std::string_view usage =
            "usage: disrupt <mover|producer> <id or index> [repair] | disrupt aisle <x,y or cell> [repair] | "
            "disrupt rush <product>";
        constexpr std::array<std::pair<std::string_view, DisruptionKind>, 4> kinds{
            {{"mover", DisruptionKind::mover_failure},
             {"producer", DisruptionKind::producer_stop},
             {"aisle", DisruptionKind::aisle_block},
             {"rush", DisruptionKind::rush_order}}};
        const auto named =
            words.empty()
                ? kinds.end()
                : std::ranges::find(kinds, words[0], &std::pair<std::string_view, DisruptionKind>::first);
        if (words.size() < 2 || words.size() > 3 || (words.size() == 3 && words[2] != "repair") ||
            named == kinds.end() || (named->second == DisruptionKind::rush_order && words.size() == 3))
            throw std::invalid_argument(std::string(usage));
        const auto kind = named->second;
        controller_.disrupt(resolve_disruption(controller_.simulation(), kind, words[1], words.size() == 3));
    }

    FactoryController controller_;
    double seconds_;
    kinetra::Camera2D camera_{};
    kinetra::SyntheticInput input_{};
    kinetra::Log *log_{};
    std::uint64_t simulation_ticks_{};
    std::uint64_t ticks_{};
    std::uint64_t fingerprint_{};
    bool quit_{};
};

}
