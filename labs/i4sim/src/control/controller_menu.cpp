#include "i4sim/control/controller_menu.h"
#include "i4sim/simulation/detail/per_tick_settings.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>

namespace i4sim {
namespace {
constexpr double parameter_step = 1.25;
constexpr unsigned coarsest_menu_step = 25, finest_menu_step = 3200;

enum class Planner { heat_astar, astar, off };

Planner planner(const MotionSettings &motion) {
    if (!motion.path_planning)
        return Planner::off;
    return motion.heatmap ? Planner::heat_astar : Planner::astar;
}

const char *planner_name(Planner planner) {
    switch (planner) {
    case Planner::astar:
        return "A*";
    case Planner::off:
        return "OFF";
    default:
        return "HEAT A*";
    }
}

void choose_planner(MotionSettings &motion, Planner choice) {
    motion.path_planning = choice != Planner::off;
    const bool heatmap = choice == Planner::heat_astar;
    if (choice != Planner::off && motion.heatmap != heatmap)
        motion.heatmap = heatmap;
}

std::string number_text(double value) {
    std::ostringstream text;
    if (value >= 100 && value < 1e9)
        text << std::llround(value);
    else
        text << std::setprecision(3) << value;
    return text.str();
}
void step_horizon(MotionSettings &motion, int delta) {
    const auto steps =
        std::clamp<long long>(std::llround(horizon_steps(motion)) + delta, 1, longest_horizon_steps);
    motion.horizon = double(steps) / motion.steps_per_second;
}

template <typename Flag> bool in_force(MotionSettings motion, Flag MotionSettings::*policy) {
    motion.*policy = true;
    return detail::policies_in_force(motion).*policy;
}

kinetra::DebugEntry check(const kinetra::DebugSetter<MotionSettings> &rows, std::string label,
                          bool MotionSettings::*setting) {
    return rows.check(std::move(label), setting);
}

kinetra::DebugEntry check(const kinetra::DebugSetter<MotionSettings> &rows, std::string label,
                          ProfileChoice<bool> MotionSettings::*setting) {
    return {
        .label = std::move(label),
        .action = [rows,
                   setting] { rows.change([setting](MotionSettings &m) { m.*setting = !(m.*setting); }); },
        .kind = kinetra::DebugEntryKind::check,
        .active = [read = rows.get, setting] { return bool(read().*setting); },
        .depth = 1};
}

void mark_legacy(kinetra::DebugEntry &entry, bool legacy) {
    if (legacy)
        entry.value = [] { return std::string("LEGACY"); };
}

constexpr kinetra::LayerRow<Layer> layer_rows[]{{"GRID", Layer::grid},
                                                {"RESERVATIONS", Layer::reservations},
                                                {"PATHS", Layer::paths},
                                                {"ROUTES", Layer::routes},
                                                {"RETREAT TARGETS", Layer::retreat_targets},
                                                {"PASSING TARGETS", Layer::passing_targets},
                                                {"VELOCITY", Layer::velocity},
                                                {"FORCES", Layer::forces},
                                                {"SEEK", Layer::seek_force},
                                                {"COLLISION", Layer::collision_force},
                                                {"BORDER", Layer::border_force},
                                                {"PREDICTIVE", Layer::predictive_force},
                                                {"RESULT", Layer::result_force},
                                                {"AIDS", Layer::aids},
                                                {"ENCOUNTER", Layer::encounter},
                                                {"WANTED", Layer::wanted},
                                                {"TRAIL", Layer::trail},
                                                {"SENSING", Layer::sensing},
                                                {"ALL BODIES", Layer::all_movers},
                                                {"BORDERS", Layer::borders},
                                                {"WALLS", Layer::walls},
                                                {"TRAFFIC ZONES", Layer::traffic_zones},
                                                {"DETECTION", Layer::detection},
                                                {"CONTACT SHAPES", Layer::contact_shapes}};

}

ControllerMenu::ControllerMenu(BlueprintSession &blueprint, ViewControl &view)
    : blueprint_(blueprint), view_(view) {
}

void ControllerMenu::add_simulation_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra_lab::add_run_rows(entries, blueprint_.time());
    entries.push_back({.label = "RESTART FLOOR",
                       .action =
                           [this] {
                               blueprint_.restart();
                               view_.forget_selection();
                           },
                       .value = [] { return std::string("R"); },
                       .depth = 1});
    entries.push_back(kinetra::debug_rate(
        "UPS", [this] { return std::uint64_t(blueprint_.simulation().updates_per_second()); },
        [this](std::uint64_t rate) { blueprint_.simulation().updates_per_second(unsigned(rate)); },
        BlueprintSession::slowest_update_rate, BlueprintSession::fastest_update_rate));
    entries.push_back(frame_rate_.entry());
    entries.push_back(
        {.label = "WORKLOAD",
         .action = [this] { blueprint_.simulation().set_workload(!blueprint_.simulation().workload()); },
         .kind = kinetra::DebugEntryKind::check,
         .active = [this] { return blueprint_.simulation().workload(); },
         .depth = 1});
    entries.push_back(kinetra_lab::zoom_entry(view_.zoom()));
    entries.push_back({.label = "FRAME SCENE", .action = [this] { view_.frame_scene(); }, .depth = 1});
    kinetra_lab::name_cards(entries, first, "i4sim.menu");
}

void ControllerMenu::add_layer_entries(std::vector<kinetra::DebugEntry> &entries, const LayerColors &colors) {
    const auto first = entries.size();
    std::vector<kinetra::LayerRow<Layer>> rows(std::begin(layer_rows), std::end(layer_rows));
    if (colors)
        for (auto &row : rows)
            row.swatch = colors(row.layer);
    kinetra::add_layer_rows(entries, view_.layers(), rows);
    kinetra_lab::name_cards(entries, first, "i4sim.layer");
}

void ControllerMenu::add_motion_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    const auto rows = blueprint_.motion_setter();
    const auto motion = [this]() -> const MotionSettings & {
        return blueprint_.simulation().motion_settings();
    };
    folds_.choices<SteeringProfile>(
        entries, {.label = "PROFILE",
                  .values = {SteeringProfile::reciprocal, SteeringProfile::original},
                  .name = profile_name,
                  .current = [motion] { return motion().profile; },
                  .choose =
                      [rows, motion](SteeringProfile profile) {
                          if (motion().profile != profile)
                              rows.change([profile](MotionSettings &m) { m.profile = profile; });
                      },
                  .card = "i4sim.menu.profile"});
    folds_.choices<Planner>(
        entries, {.label = "PLANNER",
                  .values = {Planner::heat_astar, Planner::astar, Planner::off},
                  .name = planner_name,
                  .current = [motion] { return planner(motion()); },
                  .choose =
                      [rows, motion](Planner choice) {
                          if (planner(motion()) != choice)
                              rows.change([choice](MotionSettings &m) { choose_planner(m, choice); });
                      },
                  .card = "i4sim.menu.planner"});
    auto recovery = rows.check("RECOVERY", &MotionSettings::route_recovery);
    mark_legacy(recovery, !in_force(motion(), &MotionSettings::route_recovery));
    entries.push_back(std::move(recovery));
    entries.push_back(rows.number(
        "SPEED", [](const MotionSettings &m) { return number_text(m.speed); },
        [](MotionSettings &m) { m.speed /= parameter_step; },
        [](MotionSettings &m) { m.speed *= parameter_step; }));
    entries.push_back(rows.number(
        "FORCE", [](const MotionSettings &m) { return number_text(m.acceleration_limit); },
        [](MotionSettings &m) { m.acceleration_limit /= parameter_step; },
        [](MotionSettings &m) { m.acceleration_limit *= parameter_step; }));
    entries.push_back(rows.number(
        "HORIZON", [](const MotionSettings &m) { return number_text(m.horizon); },
        [](MotionSettings &m) { step_horizon(m, -1); }, [](MotionSettings &m) { step_horizon(m, 1); }));
    entries.push_back({.label = "STEP",
                       .value = [motion] { return std::to_string(motion().steps_per_second) + "/S"; },
                       .decrease =
                           [this] {
                               const auto settings = blueprint_.simulation().motion_settings();
                               if (settings.steps_per_second / 2 >= coarsest_menu_step)
                                   blueprint_.change_step(settings, settings.steps_per_second / 2);
                           },
                       .increase =
                           [this] {
                               const auto settings = blueprint_.simulation().motion_settings();
                               if (settings.steps_per_second * 2 <= finest_menu_step)
                                   blueprint_.change_step(settings, settings.steps_per_second * 2);
                           },
                       .depth = 1});
    entries.push_back({.label = "RESET PARAMETERS",
                       .action =
                           [this] {
                               auto settings = blueprint_.simulation().motion_settings();
                               const MotionSettings defaults;
                               settings.speed = defaults.speed;
                               settings.acceleration_limit = defaults.acceleration_limit;
                               settings.horizon = defaults.horizon;
                               blueprint_.change_step(settings, defaults.steps_per_second);
                               kinetra::enable_systems(switches_, detail::motion_systems);
                           },
                       .depth = 1});
    kinetra_lab::name_cards(entries, first, "i4sim.menu");
}

void ControllerMenu::add_traffic_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    const auto rows = blueprint_.motion_setter();
    const MotionSettings &motion = blueprint_.simulation().motion_settings();
    const auto policy = [&](std::string label, auto setting, bool supported = true) {
        auto row = check(rows, std::move(label), setting);
        mark_legacy(row, !supported || !in_force(motion, setting));
        entries.push_back(std::move(row));
    };
    policy("CORRIDOR TRAFFIC", &MotionSettings::corridor_traffic);
    policy("JUNCTION TRAFFIC", &MotionSettings::junction_traffic);
    policy("PARKING TRAFFIC", &MotionSettings::parking_traffic);
    policy("PREDICTIVE PASS", &MotionSettings::predictive_passing,
           supports_predictive_passing(motion.profile));
    policy("MAKE WAY", &MotionSettings::make_way);
    policy("DEPARTURE CHECK", &MotionSettings::departure_check);
    policy("RIGHT OF WAY", &MotionSettings::right_of_way, supports_right_of_way(motion.profile));
    kinetra_lab::name_cards(entries, first, "i4sim.menu");
}

void ControllerMenu::add_system_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra::add_system_rows(entries, switches_, detail::motion_systems, "i4sim.systems");
    kinetra_lab::name_cards(entries, first, "i4sim.menu");
}

std::vector<kinetra::DebugEntry> ControllerMenu::entries(const LayerColors &colors) {
    std::vector<kinetra::DebugEntry> entries;
    folds_.sections(
        entries,
        {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }, "i4sim.menu.simulation"},
         {"LAYERS", [this, &colors](auto &rows) { add_layer_entries(rows, colors); }, "i4sim.menu.layers"},
         {"MOTION", [this](auto &rows) { add_motion_entries(rows); }, "i4sim.menu.motion"},
         {"TRAFFIC", [this](auto &rows) { add_traffic_entries(rows); }, "i4sim.menu.traffic"},
         {std::string(kinetra::systems_section), [this](auto &rows) { add_system_entries(rows); },
          "i4sim.menu.systems"}});
    kinetra_lab::name_rows(entries, "i4sim");
    return entries;
}
}
