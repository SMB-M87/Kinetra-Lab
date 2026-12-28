#pragma once
#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/simulation.h"

#include "kinetra_lab/debug.h"
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/time_control.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim {
namespace test {
struct SessionAccess;
}

class BlueprintSession {
  public:
    static constexpr unsigned slowest_update_rate = unsigned(kinetra_lab::slowest_ups),
                              fastest_update_rate = unsigned(kinetra_lab::fastest_ups);
    static_assert(fastest_update_rate <= most_updates_per_second);

    BlueprintSession(std::uint32_t seed, bool running, unsigned updates_per_second);
    BlueprintSession(const BlueprintSession &) = delete;
    BlueprintSession &operator=(const BlueprintSession &) = delete;

    bool load(const std::filesystem::path &path);
    bool run(const Blueprint &blueprint);
    bool loaded() const { return simulation_.has_value(); }
    const Simulation &simulation() const { return *simulation_; }
    Simulation &simulation() { return *simulation_; }
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    std::string_view description() const;
    bool plays_scenario() const { return scenario_.has_value(); }
    bool awaiting_start() const {
        return awaiting_start_ && time_.paused() && simulation_->state() == RunState::paused;
    }

    const std::string &message() const { return message_; }
    std::uint64_t message_revision() const { return message_revision_; }
    void report_error(const std::string &message);
    void clear_message();
    void show_for_a_while(std::string message);

    bool begin_frame(double elapsed);
    void close_later() { close_requested_ = true; }
    void suspend(bool open);
    void toggle_pause();
    void restart();
    bool can_go_on() const;
    std::shared_ptr<const Simulation> set_aside();
    std::shared_ptr<const Simulation> aside() const { return aside_; }
    void drop_aside() { aside_.reset(); }
    bool continue_with(Blueprint floor);
    bool change_floor(Blueprint floor);
    bool advance(double elapsed);
    void limit_ticks(std::uint64_t ticks) { tick_limit_ = ticks; }
    void halve_update_rate();
    void double_update_rate();
    void change_step(MotionSettings settings, unsigned steps_per_second);
    Simulation build(const MotionSettings &motion) const;
    std::uint64_t generation() const { return generation_; }
    std::uint64_t motion_revision() const { return motion_revision_; }
    kinetra::DebugSetter<MotionSettings> motion_setter();

  private:
    friend struct test::SessionAccess;

    void start(Simulation next, std::optional<Scenario> scenario, bool waits);
    bool take_changed(const Simulation &run, Blueprint floor);
    void close();
    void rebuild(bool running);
    void hold(bool paused);
    void follow_time();
    bool restart_when_due();

    std::uint32_t seed_;
    bool start_running_;
    bool awaiting_start_{};
    unsigned updates_per_second_;
    std::uint64_t tick_limit_{default_tick_limit};
    std::optional<Simulation> simulation_;
    std::shared_ptr<const Simulation> aside_;
    std::uint64_t generation_{};
    std::uint64_t motion_revision_{};
    std::optional<Scenario> scenario_;
    RestartTimer restart_timer_;
    std::string message_;
    std::uint64_t message_revision_{};
    double message_remaining_{};
    bool close_requested_{};
    kinetra::TimeControl time_;
    kinetra::ModalPause modal_pause_;
};
}
