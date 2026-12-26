#include "i4sim/control/compare.h"
#include "i4sim/simulation/detail/motion_step.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace i4sim {

MotionSettings compared(MotionSettings settings, CompareChoice choice) {
    switch (choice) {
    case CompareChoice::guarantee:
        if (guaranteed_avoidance(settings)) {
            settings.geometry.guaranteed_avoidance = false;
        } else {
            settings.profile = SteeringProfile::reciprocal;
            settings.geometry.guaranteed_avoidance = true;
        }
        break;
    case CompareChoice::steering:
        settings.profile = settings.profile == SteeringProfile::reciprocal ? SteeringProfile::improved
                                                                           : SteeringProfile::reciprocal;
        break;
    case CompareChoice::junction_traffic:
        settings.junction_traffic = !settings.junction_traffic;
        break;
    case CompareChoice::corridor_traffic:
        settings.corridor_traffic = !settings.corridor_traffic;
        break;
    case CompareChoice::predictive_passing:
        settings.predictive_passing = !settings.predictive_passing;
        break;
    case CompareChoice::make_way:
        settings.make_way = !settings.make_way;
        break;
    case CompareChoice::safety_stop:
        settings.safety_stop = !settings.safety_stop;
        break;
    }
    return settings;
}

std::string_view compare_name(CompareChoice choice) {
    switch (choice) {
    case CompareChoice::guarantee:
        return "GUARANTEED AVOIDANCE";
    case CompareChoice::steering:
        return "STEERING";
    case CompareChoice::junction_traffic:
        return "JUNCTION TRAFFIC";
    case CompareChoice::corridor_traffic:
        return "CORRIDOR TRAFFIC";
    case CompareChoice::predictive_passing:
        return "PREDICTIVE PASSING";
    case CompareChoice::make_way:
        return "MAKE WAY";
    case CompareChoice::safety_stop:
        return "SAFETY STOP";
    }
    throw std::invalid_argument("Unknown compare choice");
}

std::string_view compare_value(CompareChoice choice, const MotionSettings &settings) {
    const auto on = [](bool value) { return value ? std::string_view("ON") : std::string_view("OFF"); };
    switch (choice) {
    case CompareChoice::guarantee:
        return on(guaranteed_avoidance(settings));
    case CompareChoice::steering:
        switch (settings.profile) {
        case SteeringProfile::improved:
            return "IMPROVED";
        case SteeringProfile::original:
            return "ORIGINAL";
        case SteeringProfile::experimental_rvo:
            return "RVO";
        case SteeringProfile::reciprocal:
            return "RECIPROCAL";
        }
        break;
    case CompareChoice::junction_traffic:
        return on(settings.junction_traffic);
    case CompareChoice::corridor_traffic:
        return on(settings.corridor_traffic);
    case CompareChoice::predictive_passing:
        return on(settings.predictive_passing);
    case CompareChoice::make_way:
        return on(settings.make_way);
    case CompareChoice::safety_stop:
        return on(settings.safety_stop);
    }
    throw std::invalid_argument("Unknown compare choice");
}

std::vector<CompareChoice> compare_differences(const MotionSettings &a, const MotionSettings &b) {
    std::vector<CompareChoice> differences;
    for (const auto choice : compare_choices)
        if (compare_value(choice, a) != compare_value(choice, b))
            differences.push_back(choice);
    return differences;
}

ComparedRun::ComparedRun(const BlueprintSession &leader, CompareChoice choice)
    : choice_(choice), generation_(leader.generation()), motion_revision_(leader.motion_revision()),
      simulation_(leader.build(compared(leader.simulation().motion_settings(), choice))) {
    follow(leader);
}

void ComparedRun::follow(const BlueprintSession &leader) {
    if (!leader.loaded())
        return;
    const auto &lead = leader.simulation();
    if (leader.generation() != generation_) {
        simulation_ = leader.build(compared(lead.motion_settings(), choice_));
        generation_ = leader.generation();
        motion_revision_ = leader.motion_revision();
    } else if (leader.motion_revision() != motion_revision_) {
        simulation_.configure_motion(compared(lead.motion_settings(), choice_));
        motion_revision_ = leader.motion_revision();
    }
    if (simulation_.updates_per_second() != lead.updates_per_second())
        simulation_.updates_per_second(lead.updates_per_second());
    if (simulation_.workload() != lead.workload())
        simulation_.set_workload(lead.workload());
    for (std::size_t system = 0; system < detail::MotionPipeline::size; ++system)
        if (simulation_.system_on(system) != lead.system_on(system))
            simulation_.switch_system(system, lead.system_on(system));
    if (lead.state() == RunState::running)
        simulation_.run();
    else if (lead.state() == RunState::paused)
        simulation_.pause();
}

void ComparedRun::mirror(const Simulation &leader) {
    const auto next = simulation_.ticks() + 1;
    const auto due = std::ranges::equal_range(leader.disruptions(), next, {}, &AppliedDisruption::tick);
    for (const auto &applied : due)
        if (simulation_.has_target(applied.disruption))
            simulation_.disrupt(applied.disruption);
}

void ComparedRun::step() {
    if (simulation_.running())
        simulation_.tick();
    else
        simulation_.single_step();
}
}
