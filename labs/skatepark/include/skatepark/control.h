#pragma once

#include "skatepark/pieces.h"
#include "skatepark/rider.h"

#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/value.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/time_control.h>

#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

inline constexpr std::string_view record_kind = "skatepark";
inline constexpr std::uint32_t record_version = 1;

inline std::string_view name(Stance stance) {
    switch (stance) {
    case Stance::riding:
        return "riding";
    case Stance::crouching:
        return "crouching";
    case Stance::popping:
        return "popping";
    case Stance::fallen:
    case Stance::count:
        break;
    }
    return "fallen";
}

inline kinetra::ControlValue observation(const Rider &rider) {
    const auto &state = rider.state();
    const auto at = state.board.pose().position;
    return kinetra::ControlObject{{"x", at.x},
                                  {"y", at.y},
                                  {"height", rider.height()},
                                  {"speed", rider.speed()},
                                  {"airborne", rider.airborne()},
                                  {"backwards", state.travel < 0},
                                  {"stance", std::string(name(state.stance))},
                                  {"grinding", rider.grinding()},
                                  {"trick", name(state.tricks.last)},
                                  {"tricks", static_cast<double>(state.tricks.landed)},
                                  {"pops", static_cast<double>(state.pops)},
                                  {"falls", static_cast<double>(state.falls)}};
}

class ControlledRun {
  public:
    explicit ControlledRun(const Park &park, const Spot &start, kinetra::Log *log = nullptr)
        : park_(park_scene(park)), rider_(park_.scene, start), log_(log) {}
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    const Rider &rider() const { return rider_; }
    kinetra::TimeControl &time() { return time_; }
    std::uint64_t ticks() const { return rider_.state().ticks; }
    std::uint64_t fingerprint() const { return rider_.state().fingerprint(); }
    const bool &quit_flag() const { return quit_; }

    kinetra::ControlTarget target() {
        return {.time = &time_,
                .tick = [this] { return ticks(); },
                .log = log_,
                .quit = [this] { quit_ = true; },
                .commands = commands()};
    }

    void frame() {
        if (time_.mode() == kinetra::RunMode::paused)
            return;
        rider_.step(park_.scene, controls_);
        controls_.restart = false;
        time_.ran(1);
        if (log_)
            log_->set_time({ticks(), 0});
    }

  private:
    using Words = std::span<const std::string_view>;

    static float share(std::string_view word) {
        const auto value = kinetra_lab::number_argument<float>(word, "not a number: " + std::string(word));
        if (!std::isfinite(value) || std::abs(value) > 1)
            throw std::invalid_argument("out of range: " + std::string(word));
        return value;
    }
    bool &button(Words words, std::string_view usage) {
        if (words.size() == 1 && words[0] == "pop")
            return controls_.pop;
        if (words.size() == 1 && words[0] == "trick")
            return controls_.trick;
        throw std::invalid_argument("usage: " + std::string(usage));
    }
    static void none(Words words, std::string_view usage) {
        if (!words.empty())
            throw std::invalid_argument("usage: " + std::string(usage));
    }

    std::vector<kinetra::ControlCommand> commands() {
        return {
            {.name = "go",
             .run =
                 [this](Words words) {
                     if (words.size() != 2)
                         throw std::invalid_argument("usage: go <x> <y>");
                     controls_.direction = {share(words[0]), share(words[1])};
                 }},
            {.name = "hold", .run = [this](Words words) { button(words, "hold pop|trick") = true; }},
            {.name = "release", .run = [this](Words words) { button(words, "release pop|trick") = false; }},
            {.name = "restart",
             .run =
                 [this](Words words) {
                     none(words, "restart");
                     controls_.restart = true;
                 }},
            {.name = "observe", .query = [this](Words words) {
                 none(words, "observe");
                 return observation(rider_);
             }}};
    }

    ParkScene park_;
    Rider rider_;
    RideControls controls_{};
    kinetra::TimeControl time_;
    kinetra::Log *log_{};
    bool quit_{};
};

}
