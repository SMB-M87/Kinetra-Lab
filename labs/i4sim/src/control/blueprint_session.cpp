#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/floor_draft.h"

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
constexpr double message_seconds = 4;
}

BlueprintSession::BlueprintSession(std::uint32_t seed, bool running, unsigned updates_per_second)
    : seed_(seed), start_running_(running), updates_per_second_(updates_per_second) {
    if (updates_per_second < slowest_update_rate || updates_per_second > fastest_update_rate)
        throw std::invalid_argument("UPS must be in 1.." + std::to_string(fastest_update_rate));
}

bool BlueprintSession::load(const std::filesystem::path &path) {
    try {
        Simulation next(load_blueprint(path), seed_);
        auto scenario = load_scenario(path);
        if (scenario)
            apply_scenario(*scenario, next);
        const bool waits = !(start_running_ || scenario);
        start(std::move(next), std::move(scenario), waits);
        return true;
    } catch (const std::exception &e) {
        report_error(e.what());
        return false;
    }
}

bool BlueprintSession::run(const Blueprint &blueprint) {
    try {
        check_blueprint(blueprint);
        start(Simulation(blueprint, seed_), std::nullopt, false);
        return true;
    } catch (const std::exception &e) {
        report_error(e.what());
        return false;
    }
}

void BlueprintSession::start(Simulation next, std::optional<Scenario> scenario, bool waits) {
    simulation_ = std::move(next);
    aside_.reset();
    ++generation_;
    scenario_ = std::move(scenario);
    restart_timer_ = {};
    simulation_->updates_per_second(updates_per_second_);
    awaiting_start_ = waits;
    hold(awaiting_start_);
    clear_message();
    close_requested_ = false;
}

std::string_view BlueprintSession::description() const {
    return scenario_ ? std::string_view(scenario_->description) : std::string_view();
}

void BlueprintSession::report_error(const std::string &message) {
    message_ = message;
    ++message_revision_;
    message_remaining_ = 0;
    std::cerr << "i4sim: " << message_ << '\n';
}

void BlueprintSession::clear_message() {
    message_.clear();
    message_remaining_ = 0;
}

void BlueprintSession::show_for_a_while(std::string message) {
    message_ = std::move(message);
    ++message_revision_;
    message_remaining_ = message_seconds;
}

void BlueprintSession::close() {
    simulation_.reset();
    scenario_.reset();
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
    if (time_.paused() != paused)
        time_.set_paused(paused);
    follow_time();
}

void BlueprintSession::follow_time() {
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
                        ++motion_revision_;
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
        ++motion_revision_;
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

Simulation BlueprintSession::build(const MotionSettings &motion) const {
    if (!simulation_)
        throw std::logic_error("No blueprint is loaded");
    Simulation fresh(simulation_->blueprint(), seed_);
    fresh.updates_per_second(simulation_->updates_per_second());
    for (std::size_t system = 0; system < detail::MotionPipeline::size; ++system)
        fresh.switch_system(system, simulation_->system_on(system));
    if (scenario_) {
        auto replay = *scenario_;
        replay.motion = motion;
        apply_scenario(replay, fresh);
    } else
        fresh.configure_motion(motion);
    return fresh;
}

void BlueprintSession::rebuild(bool running) {
    try {
        auto fresh = build(simulation_->motion_settings());
        simulation_ = std::move(fresh);
    } catch (const std::exception &e) {
        close();
        report_error(e.what());
        return;
    }
    ++generation_;
    restart_timer_ = {};
    clear_message();
    awaiting_start_ = false;
    hold(!running);
}

void BlueprintSession::restart() {
    rebuild(scenario_.has_value());
    if (loaded())
        awaiting_start_ = !simulation_->running();
}

bool BlueprintSession::can_go_on() const {
    return loaded() && !scenario_ && simulation_->ticks() > 0 && simulation_->state() != RunState::finished;
}

std::shared_ptr<const Simulation> BlueprintSession::set_aside() {
    if (!can_go_on())
        return nullptr;
    aside_ = std::make_shared<const Simulation>(*std::move(simulation_));
    close();
    return aside_;
}

bool BlueprintSession::continue_with(Blueprint floor) {
    if (!aside_)
        throw std::logic_error("No run is set aside");
    if (!take_changed(*aside_, std::move(floor)))
        return false;
    aside_.reset();
    awaiting_start_ = false;
    close_requested_ = false;
    hold(false);
    return true;
}

bool BlueprintSession::change_floor(Blueprint floor) {
    if (scenario_) {
        show_for_a_while("A run with a scenario keeps its floor");
        return false;
    }
    return take_changed(*simulation_, std::move(floor));
}

bool BlueprintSession::take_changed(const Simulation &run, Blueprint floor) {
    try {
        auto changed = changed_floor(run, std::move(floor));
        const bool differs = changed.floor_changes().size() != run.floor_changes().size();
        simulation_ = std::move(changed);
        if (differs)
            ++generation_;
        clear_message();
        return true;
    } catch (const FloorChangeRefused &e) {
        show_for_a_while(refusal_message(e.refusal));
        return false;
    } catch (const std::exception &e) {
        show_for_a_while(e.what());
        return false;
    }
}

bool BlueprintSession::restart_when_due() {
    if (!scenario_ || scenario_->repeat != ScenarioRepeat::restart || !restart_timer_.due(*simulation_))
        return false;
    rebuild(simulation_->running());
    return true;
}

bool BlueprintSession::advance(double elapsed) {
    follow_time();
    const auto before = simulation_->ticks();
    simulation_->advance(elapsed, time_.mode(), time_.speed(), time_.limit(tick_limit_));
    const auto after = simulation_->ticks();
    time_.ran(after > before ? after - before : 0);
    return restart_when_due();
}
}
