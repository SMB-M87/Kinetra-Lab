#pragma once

#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_steer.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

inline constexpr std::string_view record_kind = "dotio";
inline constexpr std::uint32_t record_version = 1;

struct InspectedEnemy {
    std::size_t slot{};
    std::uint64_t generation{};
};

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

inline constexpr float control_widest_view = 65536;

inline kinetra::Vec2 decimal_pair(std::span<const std::string_view> words, std::string_view usage,
                                  float lowest, float highest) {
    if (words.size() != 2)
        throw std::invalid_argument("usage: " + std::string(usage));
    const auto value = [&](std::string_view word) {
        const auto parsed = kinetra_lab::number_argument<float>(word, "not a number: " + std::string(word));
        if (!std::isfinite(parsed))
            throw std::invalid_argument("not a number: " + std::string(word));
        if (parsed < lowest || parsed > highest)
            throw std::invalid_argument("out of range: " + std::string(word));
        return parsed;
    };
    return {value(words[0]), value(words[1])};
}

class ControlledRun {
  public:
    ControlledRun(std::uint32_t seed, Difficulty difficulty, kinetra::Log *log = nullptr)
        : application_(seed, difficulty), log_(log) {
        camera_.pixels_per_unit = initial_zoom;
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    Application &application() { return application_; }
    kinetra::TimeControl &time() { return application_.time(); }
    std::uint64_t ticks() const { return ticks_; }
    std::uint64_t fingerprint() const { return application_.fingerprint(); }
    bool quit() const { return quit_; }
    const bool &quit_flag() const { return quit_; }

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
                .quit = [this] { quit_ = true; },
                .commands = commands()};
    }

    const Commands &commands_held() const { return commands_; }
    kinetra::Vec2 view() const { return camera_.viewport; }

    void frame() {
        application_.advance(Application::tick_seconds, commands_, camera_);
        ticks_ += application_.ticks_run();
        if (log_)
            log_->set_time({ticks_, 0});
    }

  private:
    std::vector<kinetra::ControlCommand> commands() {
        constexpr float widest = std::numeric_limits<float>::max();
        return {
            {"go",
             [this](std::span<const std::string_view> words) {
                 commands_.direction = decimal_pair(words, "go <x> <y>", -1, 1);
             }},
            {"shoot",
             [this](std::span<const std::string_view> words) {
                 commands_.aim = decimal_pair(words, "shoot <x> <y>", -widest, widest);
                 commands_.shoot = true;
             }},
            {"cease",
             [this](std::span<const std::string_view> words) {
                 if (!words.empty())
                     throw std::invalid_argument("usage: cease");
                 commands_.shoot = false;
                 commands_.aim = {};
             }},
            {"view",
             [this](std::span<const std::string_view> words) {
                 camera_.viewport = decimal_pair(words, "view <width> <height>", 0, control_widest_view);
             }},
        };
    }

    Application application_;
    Commands commands_{};
    kinetra::Camera2D camera_{};
    kinetra::Log *log_{};
    std::uint64_t ticks_{};
    bool quit_{};
};

}
