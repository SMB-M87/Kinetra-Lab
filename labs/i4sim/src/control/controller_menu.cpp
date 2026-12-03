#include "i4sim/control/controller_menu.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>

namespace i4sim {
namespace {
/// Factor of one SPEED or FORCE step.
constexpr double parameter_step = 1.25;
/// Bounds of the STEP row, in steps per second: halving or doubling from the default 200
/// reaches them. The simulation accepts a wider range.
constexpr unsigned coarsest_menu_step = 25, finest_menu_step = 3200;

/// The choices of the PLANNER list, in menu order: two settings of MotionSettings shown as
/// one list, because the heatmap only matters while routes are planned.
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

/// Sets `motion` to `choice`. OFF keeps the heatmap setting, so choosing a planner again
/// later restores the costs it had.
void choose_planner(MotionSettings &motion, Planner choice) {
    motion.path_planning = choice != Planner::off;
    if (choice != Planner::off)
        motion.heatmap = choice == Planner::heat_astar;
}

/// A motion parameter for a menu row: three significant digits, and a whole number from 100
/// on, so 24000 reads as such rather than 2.4e+04; up to 1e9 it ends before the row's [-]
/// button, and larger values fall back to the exponent.
std::string number_text(double value) {
    std::ostringstream text;
    if (value >= 100 && value < 1e9)
        text << std::llround(value);
    else
        text << std::setprecision(3) << value;
    return text.str();
}
/// `motion` with its horizon moved by `delta` steps, within 1 and `longest_horizon_steps`.
void step_horizon(MotionSettings &motion, int delta) {
    const auto steps =
        std::clamp<long long>(std::llround(horizon_steps(motion)) + delta, 1, longest_horizon_steps);
    motion.horizon = double(steps) / motion.steps_per_second;
}

/// The debug layers in menu order with their row labels, each layer followed by its parts.
constexpr std::pair<std::string_view, Layer> layer_rows[]{{"GRID", Layer::grid},
                                                          {"HEATMAP", Layer::heatmap},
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
} // namespace

ControllerMenu::ControllerMenu(BlueprintSession &blueprint, ViewControl &view)
    : blueprint_(blueprint), view_(view) {
}

void ControllerMenu::add_simulation_entries(std::vector<kinetra::DebugEntry> &entries) {
    kinetra_lab::add_run_rows(entries, {.running = [this] { return blueprint_.simulation().running(); },
                                        .toggle = [this] { blueprint_.toggle_pause(); },
                                        .single_tick = [this] { blueprint_.simulation().single_step(); }});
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
}

void ControllerMenu::add_layer_entries(std::vector<kinetra::DebugEntry> &entries, const LayerColors &colors) {
    for (const auto &[label, layer] : layer_rows) {
        const Layer parent = parent_layer(layer);
        // As in Dotio, a layer lists its parts only while it is on.
        if (parent != layer && !view_.layers().selected(parent))
            continue;
        entries.push_back({.label = std::string(label),
                           .action = [this, layer] { view_.toggle_layer(layer); },
                           .kind = kinetra::DebugEntryKind::check,
                           .active = [this, layer] { return view_.layers().selected(layer); },
                           .depth = parent == layer ? 1 : 2,
                           .swatch = colors ? colors(layer) : std::nullopt});
    }
}

void ControllerMenu::add_motion_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto rows = blueprint_.motion_setter();
    const auto motion = [this]() -> const MotionSettings & {
        return blueprint_.simulation().motion_settings();
    };
    // Configuring motion replans every route, so choosing the value in effect only closes
    // the list.
    folds_.choices<SteeringProfile>(
        entries, {.label = "PROFILE",
                  .values = {SteeringProfile::improved, SteeringProfile::original,
                             SteeringProfile::experimental_rvo, SteeringProfile::reciprocal},
                  .name = profile_name,
                  .current = [motion] { return motion().profile; },
                  .choose =
                      [rows, motion](SteeringProfile profile) {
                          if (motion().profile != profile)
                              rows.change([profile](MotionSettings &m) { m.profile = profile; });
                      }});
    folds_.choices<Planner>(
        entries, {.label = "PLANNER",
                  .values = {Planner::heat_astar, Planner::astar, Planner::off},
                  .name = planner_name,
                  .current = [motion] { return planner(motion()); },
                  .choose =
                      [rows, motion](Planner choice) {
                          if (planner(motion()) != choice)
                              rows.change([choice](MotionSettings &m) { choose_planner(m, choice); });
                      }});
    entries.push_back(rows.check("RECOVERY", &MotionSettings::route_recovery));
    entries.push_back(rows.check("SAFETY STOP", &MotionSettings::safety_stop));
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
    // The step halves or doubles, and UPS with it; its own row, since the setter keeps UPS.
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
                               // Every motion system the SYSTEMS rows switched off runs again.
                               for (const auto &system : detail::motion_systems)
                                   switches_.enable(system.index);
                           },
                       .depth = 1});
}

void ControllerMenu::add_traffic_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto rows = blueprint_.motion_setter();
    entries.push_back(rows.check("CORRIDOR TRAFFIC", &MotionSettings::corridor_traffic));
    entries.push_back(rows.check("JUNCTION TRAFFIC", &MotionSettings::junction_traffic));
    entries.push_back(rows.check("PARKING TRAFFIC", &MotionSettings::parking_traffic));
    auto passing = rows.check("PREDICTIVE PASS", &MotionSettings::predictive_passing);
    // The legacy profiles keep the setting but ignore it; say so instead of hiding the row.
    // Entries are built anew after every change, so the value can be decided here.
    if (!supports_predictive_passing(blueprint_.simulation().motion_settings().profile))
        passing.value = [] { return std::string("LEGACY"); };
    entries.push_back(std::move(passing));
    entries.push_back(rows.check("MAKE WAY", &MotionSettings::make_way));
    entries.push_back(rows.check("DEPARTURE CHECK", &MotionSettings::departure_check));
    auto right_of_way = rows.check("RIGHT OF WAY", &MotionSettings::right_of_way);
    if (!supports_right_of_way(blueprint_.simulation().motion_settings().profile))
        right_of_way.value = [] { return std::string("LEGACY"); };
    entries.push_back(std::move(right_of_way));
}

void ControllerMenu::add_system_entries(std::vector<kinetra::DebugEntry> &entries) {
    kinetra_lab::add_system_rows(entries, switches_, detail::motion_systems);
}

std::vector<kinetra::DebugEntry> ControllerMenu::entries(const LayerColors &colors) {
    std::vector<kinetra::DebugEntry> entries;
    folds_.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                              {"LAYERS", [this, &colors](auto &rows) { add_layer_entries(rows, colors); }},
                              {"MOTION", [this](auto &rows) { add_motion_entries(rows); }},
                              {"TRAFFIC", [this](auto &rows) { add_traffic_entries(rows); }},
                              {std::string(kinetra_lab::systems_section),
                               [this](auto &rows) { add_system_entries(rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(view_.zoom()));
    entries.push_back({.label = "FRAME SCENE", .action = [this] { view_.frame_scene(); }});
    return entries;
}
} // namespace i4sim
