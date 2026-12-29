#pragma once

#include "evo/application.h"
#include "evo/hand.h"
#include "evo/newcomer.h"
#include "evo/rules.h"
#include "evo/world.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/debug_steer.h>

#include <charconv>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace evo {

inline constexpr std::string_view record_kind = "evo";
inline constexpr std::uint32_t record_version = 1;
inline constexpr double controlled_frame_seconds = 1.0 / static_cast<double>(Application::real_time_ups);

inline HandTool tool_of_word(std::string_view word) {
    for (const auto tool : hand_tools)
        if (kinetra::debug_id_part(hand_tool_label(tool)) == word)
            return tool;
    throw std::invalid_argument("no tool " + std::string(word));
}

inline std::uint32_t creature_of_word(std::string_view word) {
    std::uint32_t id{};
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), id);
    if (error != std::errc{} || end != word.data() + word.size())
        throw std::invalid_argument("not a creature's number: " + std::string(word));
    return id;
}

inline void run_hand_command(Application &application, std::span<const std::string_view> words) {
    const bool moves = !words.empty() && words[0] == kinetra::debug_id_part(hand_tool_label(HandTool::move));
    if (moves && words.size() != 4)
        throw std::invalid_argument("usage: hand move <creature> <x> <y>");
    if (!moves && words.size() != 3)
        throw std::invalid_argument("usage: hand <tool> <x> <y>");
    const auto tool = tool_of_word(words[0]);
    const auto creature = moves ? std::optional{creature_of_word(words[1])} : std::nullopt;
    const auto place = words.last(2);
    const float x = number_of_word(place[0]);
    const kinetra::Vec2 point{x, number_of_word(place[1])};
    if (const auto refusal = application.touch_refusal(tool, point, creature); !refusal.empty())
        throw std::invalid_argument(refusal);
    application.touch(tool, point, creature);
}

inline void run_rule_command(Application &application, std::span<const std::string_view> words) {
    if (words.size() == 1 && words[0] == "reset") {
        application.reset_rules();
        return;
    }
    if (words.size() != 2)
        throw std::invalid_argument("usage: rule <name> <value> | rule reset");
    const auto rule = rule_named(words[0]);
    if (!rule)
        throw std::invalid_argument("no rule " + std::string(words[0]));
    application.change_rule(*rule, rule_value(*rule, words[1]));
}

inline void run_send_command(Application &application, std::span<const std::string_view> words) {
    if (words.size() != 2)
        throw std::invalid_argument("usage: send <name> <code>");
    application.send(read_newcomer(newcomer_of_word(words[0]) + ' ' + std::string(words[1])));
}

inline void run_documentary_command(Application &application, std::span<const std::string_view> words) {
    if (words.size() != 1 || (words[0] != "on" && words[0] != "off"))
        throw std::invalid_argument("usage: documentary on|off");
    application.set_documentary(words[0] == "on");
}

class ControlledRun {
  public:
    ControlledRun(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings,
                  std::optional<Founder> hunter, kinetra::Log *log = nullptr)
        : application_(seed, std::move(founders), settings), log_(log) {
        begin(std::move(hunter));
    }
    ControlledRun(World world, std::optional<Founder> hunter, kinetra::Log *log = nullptr)
        : application_(std::move(world)), log_(log), ticks_(application_.world().ticks()) {
        begin(std::move(hunter));
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    Application &application() { return application_; }
    kinetra::TimeControl &time() { return application_.time(); }
    std::uint64_t ticks() const { return ticks_; }
    std::uint64_t fingerprint() const { return application_.world().fingerprint(); }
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
                .log = log_,
                .quit = [this] { quit_ = true; },
                .commands =
                    {{.name = "hand", .run = [this](auto words) { run_hand_command(application_, words); }},
                     {.name = "rule", .run = [this](auto words) { run_rule_command(application_, words); }},
                     {.name = "send", .run = [this](auto words) { run_send_command(application_, words); }},
                     {.name = "documentary",
                      .run = [this](auto words) { run_documentary_command(application_, words); }}},
                .outcome = [this] { return outcome(); }};
    }

    void frame() {
        application_.advance(controlled_frame_seconds, {}, camera_);
        ticks_ += application_.ticks_run();
        if (log_)
            log_->set_time({ticks_, 0});
    }

  private:
    void begin(std::optional<Founder> hunter) {
        camera_.viewport = {1280, 800};
        application_.set_view(View::lab);
        if (hunter)
            application_.give_hunter_founder(std::move(*hunter));
    }

    kinetra::ControlOutcome outcome() const {
        const auto count = census(application_.world());
        const auto number = [](auto value) { return static_cast<double>(value); };
        return {.ended = count.population == 0,
                .reason = count.population == 0 ? "no creature lives" : "",
                .numbers = {{"creatures", number(count.population)},
                            {"hunters", number(count.hunters)},
                            {"food", number(count.food)},
                            {"births", number(application_.world().tally().births)},
                            {"mean_generation", number(count.mean_generation)}}};
    }

    Application application_;
    kinetra::Camera2D camera_{};
    kinetra::Log *log_{};
    std::uint64_t ticks_{};
    bool quit_{};
};

}
