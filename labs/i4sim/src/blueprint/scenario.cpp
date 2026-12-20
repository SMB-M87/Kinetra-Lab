#include "i4sim/blueprint/scenario.h"
#include "i4sim/blueprint/detail/json_fields.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace i4sim {
namespace {
using json_fields::Json;
using json_fields::lower;

constexpr std::array<std::string_view, 4> profile_names{"improved", "original", "experimentalrvo",
                                                        "reciprocal"};

constexpr std::array<std::string_view, 3> repeat_names{"none", "shuttle", "restart"};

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
double parameter(const Json &object, const char *key, double fallback) {
    if (!object.contains(key))
        return fallback;
    const auto &value = object.at(key);
    const double result = value.is_number() ? value.get<double>() : 0;
    if (!value.is_number() || !std::isfinite(result) || result <= 0)
        throw std::runtime_error(std::string(key) + " must be a positive number");
    return result;
}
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

std::string number_text(double value) {
    std::ostringstream text;
    text << value;
    return text.str();
}

ScenarioDisruption disruption(const Json &object) {
    only_keys(object, {"seconds", "mover", "producer", "aisle", "product", "repair"}, "scenario.disruptions");
    const int named = int(object.contains("mover")) + int(object.contains("producer")) +
                      int(object.contains("aisle")) + int(object.contains("product"));
    if (named != 1)
        throw std::runtime_error("A disruption names one of a mover, a producer, an aisle or a product");
    if (!object.contains("seconds") || !object.at("seconds").is_number() ||
        !std::isfinite(object.at("seconds").get<double>()) || object.at("seconds").get<double>() < 0)
        throw std::runtime_error("A disruption needs seconds of zero or more");
    const double seconds = object.at("seconds").get<double>();
    const bool repair = flag(object, "repair", false);
    if (object.contains("aisle")) {
        const auto &aisle = object.at("aisle");
        if (aisle.is_number_unsigned())
            return {seconds, DisruptionKind::aisle_block, std::to_string(aisle.get<std::uint64_t>()), repair};
        if (!aisle.is_object())
            throw std::runtime_error("A disruption's aisle is a cell number or a position {x, y}");
        only_keys(aisle, {"x", "y"}, "scenario.disruptions[].aisle");
        const auto point = json_fields::vector(aisle);
        return {seconds, DisruptionKind::aisle_block, number_text(point.x) + "," + number_text(point.y),
                repair};
    }
    if (object.contains("product")) {
        if (!object.at("product").is_number_unsigned())
            throw std::runtime_error("A disruption's product is a product number");
        if (repair)
            throw std::runtime_error("A rush order cannot be repaired");
        return {seconds, DisruptionKind::rush_order,
                std::to_string(object.at("product").get<std::uint64_t>()), false};
    }
    const char *key = object.contains("mover") ? "mover" : "producer";
    if (!object.at(key).is_string() || object.at(key).get<std::string>().empty())
        throw std::runtime_error(std::string("A disruption's ") + key + " must be an ID");
    return {seconds, object.contains("mover") ? DisruptionKind::mover_failure : DisruptionKind::producer_stop,
            object.at(key).get<std::string>(), repair};
}
}

namespace {
std::optional<std::uint64_t> whole_number(std::string_view text) {
    if (text.empty() || text.size() >= 19 ||
        !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
        return std::nullopt;
    return std::stoull(std::string(text));
}

std::optional<std::size_t> aisle_cell(const Simulation &simulation, std::string_view target) {
    const auto &floor = simulation.floor_plan();
    int cell = -1;
    if (const auto comma = target.find(','); comma != std::string_view::npos) {
        try {
            std::size_t used = 0;
            const std::string x(target.substr(0, comma)), y(target.substr(comma + 1));
            const float px = std::stof(x, &used);
            if (used != x.size())
                return std::nullopt;
            const float py = std::stof(y, &used);
            if (used != y.size())
                return std::nullopt;
            cell = floor.grid().cell({px, py});
        } catch (const std::logic_error &) {
            return std::nullopt;
        }
    } else if (const auto number = whole_number(target);
               number &&
               *number < std::uint64_t(floor.grid().width()) * std::uint64_t(floor.grid().height())) {
        cell = int(*number);
    }
    if (!floor.aisle_origin(cell))
        return std::nullopt;
    return std::size_t(cell);
}
}

Disruption resolve_disruption(const Simulation &simulation, DisruptionKind kind, std::string_view target,
                              bool repair) {
    if (kind == DisruptionKind::aisle_block) {
        const auto cell = aisle_cell(simulation, target);
        if (!cell)
            throw std::runtime_error("A disruption names no aisle on free floor: " + std::string(target));
        return {kind, *cell, !repair};
    }
    if (kind == DisruptionKind::rush_order) {
        const auto product = whole_number(target);
        if (!product)
            throw std::runtime_error("A rush order names a product number: " + std::string(target));
        if (repair)
            throw std::runtime_error("A rush order cannot be repaired");
        return {kind, std::size_t(*product), true};
    }
    std::optional<std::size_t> index;
    const auto find = [&](const auto &items) {
        for (std::size_t i = 0; i < items.size(); ++i)
            if (items[i].definition.id == target)
                index = i;
        if (!index && !target.empty() &&
            std::ranges::all_of(target, [](char c) { return c >= '0' && c <= '9'; }) && target.size() < 10) {
            const auto number = std::stoull(std::string(target));
            if (number < items.size())
                index = std::size_t(number);
        }
    };
    if (kind == DisruptionKind::mover_failure)
        find(simulation.fleet().movers);
    else
        find(simulation.production().producers());
    if (!index)
        throw std::runtime_error(std::string("A disruption names no ") +
                                 (kind == DisruptionKind::mover_failure ? "mover" : "producer") + ": " +
                                 std::string(target));
    return {kind, *index, !repair};
}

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
        only_keys(section, {"description", "motion", "workload", "goals", "repeat", "disruptions"},
                  "scenario");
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
        if (section.contains("disruptions")) {
            if (!section.at("disruptions").is_array())
                throw std::runtime_error("scenario.disruptions must be an array");
            for (const auto &entry : section.at("disruptions"))
                scenario.disruptions.push_back(disruption(entry));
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
    std::vector<ScheduledDisruption> schedule;
    for (const auto &entry : scenario.disruptions)
        schedule.push_back(
            {resolve_disruption(simulation, entry.kind, entry.target, entry.repair), entry.seconds});
    if (!schedule.empty())
        simulation.schedule(std::move(schedule));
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
}
