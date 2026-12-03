#include "i4sim/controller.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
using kinetra::Camera2D;
using kinetra::Input;
using kinetra::Key;

/// Factor of one SPEED or FORCE step.
constexpr double parameter_step = 1.25;
/// Bounds of the STEP row, in steps per second: halving or doubling from the default 200
/// reaches them. The simulation accepts a wider range.
constexpr unsigned coarsest_menu_step = 25, finest_menu_step = 3200;
/// Size of the RUN button in screen pixels, the margin it keeps from the viewport's sides, and
/// its top: below the 24-pixel toolbar, in the band the camera fit keeps free above the floor.
constexpr Vec2 start_button_size{200, 40};
constexpr float start_button_margin = 16, start_button_top = 30;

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

std::string goal_rejection_message(GoalRejection rejection) {
    switch (rejection) {
    case GoalRejection::held:
        return "GOAL REJECTED: MOVER HELD";
    case GoalRejection::carrying:
        return "GOAL REJECTED: MOVER CARRIES A PRODUCT";
    case GoalRejection::blocked:
        return "GOAL REJECTED: CELL BLOCKED";
    case GoalRejection::no_room:
        return "GOAL REJECTED: NO ROOM FOR THE MOVER";
    case GoalRejection::unreachable:
        break;
    }
    return "GOAL REJECTED: NO ROUTE";
}

kinetra::Aabb start_button(Vec2 viewport) {
    const float width = std::max(0.f, std::min(start_button_size.x, viewport.x - 2 * start_button_margin));
    const Vec2 corner{(viewport.x - width) / 2, start_button_top};
    return {corner, corner + Vec2{width, start_button_size.y}};
}

FactoryController::FactoryController(std::uint32_t seed, bool running, unsigned updates_per_second)
    : blueprint_(seed, running, updates_per_second) {
}

bool FactoryController::load(const std::filesystem::path &path) {
    if (!blueprint_.load(path))
        return false;
    view_.forget_selection();
    view_.fit_later();
    return true;
}

bool FactoryController::begin_frame(double elapsed) {
    // A close leaves nothing for the selection to index.
    if (!blueprint_.begin_frame(elapsed)) {
        view_.forget_selection();
        return false;
    }
    return true;
}

void FactoryController::update_camera(Camera2D &camera) {
    // The fit reads the floor; a call without a blueprint, which the contract excludes,
    // leaves the camera alone.
    if (loaded())
        view_.update_camera(camera, simulation().blueprint().dimension);
}

void FactoryController::handle_keys(const Input &input, Camera2D &camera) {
    if (input.hit(Key::p) || input.hit(Key::space))
        blueprint_.toggle_pause();
    if (input.hit(Key::r)) {
        blueprint_.restart();
        view_.forget_selection();
        if (!loaded())
            return;
    }
    if (input.hit(Key::g))
        blueprint_.simulation().set_workload(!simulation().workload());
    if (input.hit(Key::f))
        view_.frame_scene_now(camera, simulation().blueprint().dimension);
    const std::pair<Key, Layer> layer_keys[]{{Key::one, Layer::grid},     {Key::two, Layer::heatmap},
                                             {Key::three, Layer::paths},  {Key::four, Layer::forces},
                                             {Key::five, Layer::borders}, {Key::six, Layer::detection}};
    for (const auto &[key, layer] : layer_keys)
        if (input.hit(key))
            view_.toggle_layer(layer);
    if (input.hit(Key::q))
        blueprint_.halve_update_rate();
    if (input.hit(Key::e))
        blueprint_.double_update_rate();
}

void FactoryController::pick(Vec2 point, bool toggle) {
    auto &simulation = blueprint_.simulation();
    for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
        if (bounds(simulation.fleet().movers[i].body).overlaps({point, point})) {
            view_.select_mover(i);
            if (toggle)
                simulation.toggle_mover(i);
            return;
        }
    // A producer is picked within its drawn symbol: half the larger cell side.
    const auto cell = simulation.blueprint().cell_size;
    const float radius = std::max(cell.x, cell.y) / 2;
    for (std::size_t i = 0; i < simulation.production().producers().size(); ++i)
        if (distance(point, simulation.production().producers()[i].definition.position) <= radius) {
            view_.select_producer(i);
            if (toggle)
                simulation.toggle_producer(i);
            return;
        }
    if (!toggle)
        view_.clear_selected_producer();
}

void FactoryController::handle_pointer(const Input &input, const Camera2D &camera) {
    if (!input.clicked && !input.right_clicked)
        return;
    if (awaiting_start() && start_button(camera.viewport).overlaps({input.mouse, input.mouse})) {
        if (input.clicked)
            blueprint_.toggle_pause();
        return;
    }
    const auto point = flip_y(camera.screen_to_world(input.mouse));
    const bool shift = input.down(Key::shift);
    if (shift && input.clicked && view_.selected_mover()) {
        if (const auto result = blueprint_.simulation().move_to(*view_.selected_mover(), point))
            clear_message();
        else
            blueprint_.show_for_a_while(goal_rejection_message(*result.rejection));
    } else {
        // Shift+right-click inspects in Dotio, so here it selects without holding or blocking.
        pick(point, input.right_clicked && !shift);
    }
}

void FactoryController::handle_input(double elapsed, const Input &input, Camera2D &camera,
                                     PanelState panels) {
    // Simulation::advance rejects the same values, but only after the input was applied.
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    update_camera(camera);
    handle_keys(input, camera);
    if (!loaded())
        return;
    // The ZOOM row's steps are taken even outside debug mode, so none is left over for the
    // frame that switches it on.
    const bool wheel_zooms = panels.debug_mode && !panels.pointer_captured;
    view_.move_camera(camera, wheel_zooms ? input.wheel : 0, kinetra_lab::direction(input), elapsed);
    if (!panels.pointer_captured)
        handle_pointer(input, camera);
    // The forces are drawn in debug mode and listed by the inspector of a selected mover. The
    // kept steering shows another choice at once, also while paused.
    blueprint_.simulation().keep_steering(true);
    blueprint_.simulation().diagnose_forces(panels.debug_mode || view_.selected_mover().has_value());
    blueprint_.simulation().record_aids(view_.aided_movers(panels.debug_mode), view_.selected_mover());
    // A replay of a restarting scene is a new simulation.
    if (blueprint_.advance(elapsed))
        view_.forget_selection();
    view_.update_trails(simulation(), panels.debug_mode);
    view_.follow_selected(camera, simulation());
}

void FactoryController::add_simulation_entries(std::vector<kinetra::DebugEntry> &entries) {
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

void FactoryController::add_layer_entries(std::vector<kinetra::DebugEntry> &entries,
                                          const LayerColors &colors) {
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

void FactoryController::add_motion_entries(std::vector<kinetra::DebugEntry> &entries) {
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
    entries.push_back(rows.check("RECOVERY", &MotionSettings::recovery));
    entries.push_back(rows.check("SAFETY STOP", &MotionSettings::safety_stop));
    entries.push_back(rows.number(
        "SPEED", [](const MotionSettings &m) { return number_text(m.speed); },
        [](MotionSettings &m) { m.speed /= parameter_step; },
        [](MotionSettings &m) { m.speed *= parameter_step; }));
    entries.push_back(rows.number(
        "FORCE", [](const MotionSettings &m) { return number_text(m.force); },
        [](MotionSettings &m) { m.force /= parameter_step; },
        [](MotionSettings &m) { m.force *= parameter_step; }));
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
                               settings.force = defaults.force;
                               settings.horizon = defaults.horizon;
                               blueprint_.change_step(settings, defaults.steps_per_second);
                           },
                       .depth = 1});
}

void FactoryController::add_traffic_entries(std::vector<kinetra::DebugEntry> &entries) {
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

std::vector<kinetra::DebugEntry> FactoryController::menu(const LayerColors &colors) {
    std::vector<kinetra::DebugEntry> entries;
    folds_.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                              {"LAYERS", [this, &colors](auto &rows) { add_layer_entries(rows, colors); }},
                              {"MOTION", [this](auto &rows) { add_motion_entries(rows); }},
                              {"TRAFFIC", [this](auto &rows) { add_traffic_entries(rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(view_.zoom()));
    entries.push_back({.label = "FRAME SCENE", .action = [this] { view_.frame_scene(); }});
    return entries;
}
} // namespace i4sim
