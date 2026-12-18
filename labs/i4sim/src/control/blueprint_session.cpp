#include "i4sim/control/blueprint_session.h"

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
/// How long a rejected command stays on screen, in seconds.
constexpr double message_seconds = 4;
} // namespace

BlueprintSession::BlueprintSession(std::uint32_t seed, bool running, unsigned updates_per_second)
    : seed_(seed), start_running_(running), updates_per_second_(updates_per_second) {
    if (updates_per_second < slowest_update_rate || updates_per_second > fastest_update_rate)
        throw std::invalid_argument("UPS must be in 1.." + std::to_string(fastest_update_rate));
}

bool BlueprintSession::load(const std::filesystem::path &path) {
    try {
        // Built aside, so a blueprint or scenario that fails leaves the loaded one intact.
        Simulation next(load_blueprint(path), seed_);
        auto scenario = load_scenario(path);
        if (scenario)
            apply_scenario(*scenario, next);
        simulation_ = std::move(next);
        scenario_ = std::move(scenario);
        restart_timer_ = {};
        simulation_->updates_per_second(updates_per_second_);
        // A scene's goals are set to be watched, so it plays at once; a floor waits for RUN.
        awaiting_start_ = !(start_running_ || scenario_);
        hold(awaiting_start_);
        clear_message();
        // A close_later() request was for the blueprint this load replaced.
        close_requested_ = false;
        return true;
    } catch (const std::exception &e) {
        report_error(e.what());
        return false;
    }
}

std::string_view BlueprintSession::description() const {
    return scenario_ ? std::string_view(scenario_->description) : std::string_view();
}

void BlueprintSession::report_error(const std::string &message) {
    message_ = message;
    message_remaining_ = 0;
    std::cerr << "i4sim: " << message_ << '\n';
}

void BlueprintSession::clear_message() {
    message_.clear();
    message_remaining_ = 0;
}

void BlueprintSession::show_for_a_while(std::string message) {
    message_ = std::move(message);
    message_remaining_ = message_seconds;
}

void BlueprintSession::close() {
    simulation_.reset();
    scenario_.reset();
    // The saved pause state belonged to this simulation; the next one starts fresh.
    modal_pause_ = {};
    close_requested_ = false;
}

bool BlueprintSession::begin_frame(double elapsed) {
    if (close_requested_)
        close();
    if (message_remaining_ > 0) {
        message_remaining_ = std::max(0.0, message_remaining_ - elapsed);
        if (message_remaining_ == 0)
            clear_message();
    }
    return loaded();
}

void BlueprintSession::hold(bool paused) {
    // Only a change: resuming would drop a tick queued for this frame.
    if (time_.paused() != paused)
        time_.set_paused(paused);
    follow_time();
}

void BlueprintSession::follow_time() {
    // A finished simulation ignores both and stays finished. A run to a tick (the agent
    // channel's run-to) runs, though the run counts as paused until it stops there.
    if (time_.paused() && !time_.running_to())
        simulation_->pause();
    else
        simulation_->run();
    if (simulation_->running())
        awaiting_start_ = false;
}

void BlueprintSession::suspend(bool open) {
    hold(modal_pause_.update(open, time_.paused()));
}

void BlueprintSession::toggle_pause() {
    hold(!time_.paused());
}

kinetra::DebugSetter<MotionSettings> BlueprintSession::motion_setter() {
    return {.get = [this] { return simulation_->motion_settings(); },
            .set =
                [this](const MotionSettings &settings) {
                    try {
                        simulation_->configure_motion(settings);
                        clear_message();
                    } catch (const std::exception &e) {
                        show_for_a_while(e.what());
                    }
                }};
}

void BlueprintSession::change_step(MotionSettings settings, unsigned steps_per_second) {
    const unsigned before = simulation_->motion_settings().steps_per_second;
    settings.steps_per_second = steps_per_second;
    try {
        simulation_->configure_motion(settings);
        clear_message();
    } catch (const std::exception &e) {
        show_for_a_while(horizon_steps(settings) > float(longest_horizon_steps)
                             ? "HORIZON TOO LONG FOR THIS STEP: AT MOST " +
                                   std::to_string(longest_horizon_steps) + " STEPS"
                             : std::string(e.what()));
        return;
    }
    const double scaled = double(simulation_->updates_per_second()) * steps_per_second / before;
    simulation_->updates_per_second(unsigned(
        std::clamp(std::llround(scaled), (long long)slowest_update_rate, (long long)fastest_update_rate)));
}

void BlueprintSession::halve_update_rate() {
    simulation_->updates_per_second(std::max(slowest_update_rate, simulation_->updates_per_second() / 2));
}

void BlueprintSession::double_update_rate() {
    const unsigned rate = simulation_->updates_per_second();
    simulation_->updates_per_second(rate > fastest_update_rate / 2 ? fastest_update_rate : rate * 2);
}

void BlueprintSession::rebuild(bool running) {
    const auto motion = simulation_->motion_settings();
    Simulation fresh(simulation_->blueprint(), seed_);
    fresh.updates_per_second(simulation_->updates_per_second());
    // Like the motion settings, the systems switched off in the debug menu stay off, so a
    // replayed scene does not switch them back on unasked.
    for (std::size_t system = 0; system < detail::MotionPipeline::size; ++system)
        fresh.switch_system(system, simulation_->system_on(system));
    simulation_ = std::move(fresh);
    restart_timer_ = {};
    clear_message();
    if (scenario_) {
        // Replay the scene with the motion settings in use, so a changed setting can be
        // compared against the original run.
        auto replay = *scenario_;
        replay.motion = motion;
        try {
            apply_scenario(replay, *simulation_);
        } catch (const std::exception &e) {
            // A partly applied scene is not the scene; close the blueprint with the cause,
            // as a failed load leaves none.
            close();
            report_error(e.what());
            return;
        }
    } else
        simulation_->configure_motion(motion);
    // Only restart() makes a paused rebuild wait for RUN; a scheduled replay of a paused
    // scene keeps the pause the operator chose.
    awaiting_start_ = false;
    hold(!running);
}

void BlueprintSession::restart() {
    // A scene restarts as it loads: running. A floor waits for RUN again.
    rebuild(scenario_.has_value());
    if (loaded())
        awaiting_start_ = !simulation_->running();
}

bool BlueprintSession::restart_when_due() {
    if (!scenario_ || scenario_->repeat != ScenarioRepeat::restart || !restart_timer_.due(*simulation_))
        return false;
    // A scheduled replay keeps the show's run state.
    rebuild(simulation_->running());
    return true;
}

bool BlueprintSession::advance(double elapsed) {
    follow_time();
    // A run to a tick (the agent channel's run-to) stops there: no frame runs past it.
    const auto before = simulation_->ticks();
    simulation_->advance(elapsed, time_.mode(), time_.speed(), time_.limit(tick_limit_));
    const auto after = simulation_->ticks();
    time_.ran(after > before ? after - before : 0);
    return restart_when_due();
}
} // namespace i4sim
