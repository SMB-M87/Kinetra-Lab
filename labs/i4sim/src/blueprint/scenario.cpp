#include "i4sim/blueprint/scenario.h"
#include "i4sim/blueprint/detail/json_fields.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace i4sim {
namespace {
using json_fields::Json;
using json_fields::lower;

/// Profile names as written in a scenario, in SteeringProfile order.
constexpr std::array<std::string_view, 4> profile_names{"improved", "original", "experimentalrvo",
                                                        "reciprocal"};

/// Repeat modes as written in a scenario, in ScenarioRepeat order.
constexpr std::array<std::string_view, 3> repeat_names{"none", "shuttle", "restart"};

/// Rejects keys of `object` that are not in `allowed` (lower case), naming `where`.
void only_keys(const Json &object, std::initializer_list<std::string_view> allowed, std::string_view where) {
    if (!object.is_object())
        throw std::runtime_error(std::string(where) + " must be an object");
    for (auto it = object.begin(); it != object.end(); ++it) {
        bool known = false;
        for (const auto key : allowed)
            known = known || it.key() == key;
        if (!known)
            throw std::runtime_error("Unknown property in " + std::string(where) + ": " + it.key());
    }
}
bool flag(const Json &object, const char *key, bool fallback) {
    if (!object.contains(key))
        return fallback;
    if (!object.at(key).is_boolean())
        throw std::runtime_error(std::string(key) + " must be true or false");
    return object.at(key).get<bool>();
}
/// The motion parameter `key` of `object`, or `fallback` when it is absent. Checked here, with
/// the limits `Simulation::configure_motion` enforces, so the error names the file.
double parameter(const Json &object, const char *key, double fallback) {
    if (!object.contains(key))
        return fallback;
    const auto &value = object.at(key);
    const double result = value.is_number() ? value.get<double>() : 0;
    if (!value.is_number() || !std::isfinite(result) || result <= 0)
        throw std::runtime_error(std::string(key) + " must be a positive number");
    return result;
}
/// The step of `object`'s `stepsPerSecond`, or `fallback` when it is absent.
unsigned steps_per_second(const Json &object, unsigned fallback) {
    if (!object.contains("stepspersecond"))
        return fallback;
    const auto &value = object.at("stepspersecond");
    if (!value.is_number_integer() || value.get<std::int64_t>() < std::int64_t(fewest_steps_per_second) ||
        value.get<std::int64_t>() > std::int64_t(most_steps_per_second))
        throw std::runtime_error("stepsPerSecond must be a whole number from " +
                                 std::to_string(fewest_steps_per_second) + " to " +
                                 std::to_string(most_steps_per_second));
    return unsigned(value.get<std::int64_t>());
}
SteeringProfile profile(const Json &value) {
    if (!value.is_string())
        throw std::runtime_error("profile must be a string");
    // "experimentalRvo" and "experimental_rvo" both name the RVO profile.
    std::string name;
    for (const char c : lower(value.get<std::string>()))
        if (c != '_')
            name += c;
    for (std::size_t i = 0; i < profile_names.size(); ++i)
        if (name == profile_names[i])
            return SteeringProfile(i);
    throw std::runtime_error("Unknown profile: " + value.get<std::string>());
}
MotionSettings motion(const Json &object, std::string_view where) {
    only_keys(object,
              {"profile", "pathplanning", "heatmap", "recovery", "parkingtraffic", "junctiontraffic",
               "corridortraffic", "predictivepassing", "makeway", "departurecheck", "rightofway",
               "safetystop", "speed", "force", "horizon", "stepspersecond"},
              where);
    MotionSettings settings;
    if (object.contains("profile"))
        settings.profile = profile(object.at("profile"));
    settings.path_planning = flag(object, "pathplanning", settings.path_planning);
    settings.heatmap = flag(object, "heatmap", settings.heatmap);
    settings.route_recovery = flag(object, "recovery", settings.route_recovery);
    settings.parking_traffic = flag(object, "parkingtraffic", settings.parking_traffic);
    settings.junction_traffic = flag(object, "junctiontraffic", settings.junction_traffic);
    settings.corridor_traffic = flag(object, "corridortraffic", settings.corridor_traffic);
    settings.predictive_passing = flag(object, "predictivepassing", settings.predictive_passing);
    settings.make_way = flag(object, "makeway", settings.make_way);
    settings.departure_check = flag(object, "departurecheck", settings.departure_check);
    settings.right_of_way = flag(object, "rightofway", settings.right_of_way);
    settings.safety_stop = flag(object, "safetystop", settings.safety_stop);
    settings.speed = parameter(object, "speed", settings.speed);
    settings.acceleration_limit = parameter(object, "force", settings.acceleration_limit);
    settings.horizon = parameter(object, "horizon", settings.horizon);
    settings.steps_per_second = steps_per_second(object, settings.steps_per_second);
    if (horizon_steps(settings) > float(longest_horizon_steps))
        throw std::runtime_error("horizon must be at most " + std::to_string(longest_horizon_steps) +
                                 " steps: " + std::to_string(longest_horizon_steps) +
                                 " / stepsPerSecond seconds");
    return settings;
}
ScenarioRepeat repeat(const Json &value) {
    if (!value.is_string())
        throw std::runtime_error("scenario.repeat must be a string");
    const auto name = lower(value.get<std::string>());
    for (std::size_t i = 0; i < repeat_names.size(); ++i)
        if (name == repeat_names[i])
            return ScenarioRepeat(i);
    throw std::runtime_error("Unknown repeat: " + value.get<std::string>());
}
ScenarioGoal goal(const Json &object) {
    only_keys(object, {"mover", "position"}, "scenario.goals");
    if (!object.contains("mover") || !object.at("mover").is_string() ||
        object.at("mover").get<std::string>().empty())
        throw std::runtime_error("A goal needs a mover ID");
    if (!object.contains("position"))
        throw std::runtime_error("A goal needs a position");
    only_keys(object.at("position"), {"x", "y"}, "scenario.goals[].position");
    return {object.at("mover").get<std::string>(), json_fields::vector(object.at("position"))};
}
} // namespace

MotionSettings parse_motion_settings(std::string_view text, std::string_view where) {
    Json object;
    try {
        object = json_fields::normalize(Json::parse(text));
    } catch (const nlohmann::json::exception &e) {
        throw std::runtime_error(std::string(where) + ": " + e.what());
    }
    return motion(object, where);
}

std::optional<Scenario> load_scenario(const std::filesystem::path &path) {
    try {
        std::ifstream stream(path);
        if (!stream)
            throw std::runtime_error("Cannot open file");
        const auto root = json_fields::normalize(Json::parse(stream));
        if (!root.contains("scenario"))
            return std::nullopt;
        const auto &section = root.at("scenario");
        only_keys(section, {"description", "motion", "workload", "goals", "repeat"}, "scenario");
        Scenario scenario;
        if (section.contains("description")) {
            if (!section.at("description").is_string())
                throw std::runtime_error("scenario.description must be a string");
            scenario.description = section.at("description").get<std::string>();
        }
        if (section.contains("motion"))
            scenario.motion = motion(section.at("motion"), "scenario.motion");
        scenario.workload = flag(section, "workload", scenario.workload);
        if (section.contains("repeat"))
            scenario.repeat = repeat(section.at("repeat"));
        if (section.contains("goals")) {
            if (!section.at("goals").is_array())
                throw std::runtime_error("scenario.goals must be an array");
            for (const auto &entry : section.at("goals"))
                scenario.goals.push_back(goal(entry));
        }
        return scenario;
    } catch (const std::exception &e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}

void apply_scenario(const Scenario &scenario, Simulation &simulation) {
    simulation.configure_motion(scenario.motion);
    simulation.set_workload(scenario.workload);
    const auto &movers = simulation.blueprint().movers;
    for (const auto &target : scenario.goals) {
        // load_blueprint prefixes IDs with the model, so match the blueprint's own form.
        std::optional<std::size_t> index;
        for (std::size_t i = 0; i < movers.size(); ++i) {
            if (movers[i].id != model_name(movers[i].model) + "_" + target.mover)
                continue;
            if (index)
                throw std::runtime_error("Scenario goal mover is ambiguous: " + target.mover);
            index = i;
        }
        if (!index)
            throw std::runtime_error("Scenario goal names no mover: " + target.mover);
        const auto sent = scenario.repeat == ScenarioRepeat::shuttle
                              ? simulation.shuttle(*index, target.position)
                              : simulation.move_to(*index, target.position);
        if (!sent)
            throw std::runtime_error("Scenario goal rejected for mover " + target.mover);
    }
}

bool RestartTimer::due(const Simulation &simulation) {
    const auto &movers = simulation.fleet().movers;
    const bool settled = std::all_of(movers.begin(), movers.end(),
                                     [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
    if (!settled) {
        settled_.reset();
        return false;
    }
    if (!settled_)
        settled_ = simulation.ticks();
    return simulation.ticks() - *settled_ >= steps_in(shuttle_pause_seconds, simulation.motion_settings());
}
} // namespace i4sim
