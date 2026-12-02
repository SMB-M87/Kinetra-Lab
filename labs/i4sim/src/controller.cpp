#include "i4sim/controller.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
using kinetra::Camera2D;
using kinetra::Input;
using kinetra::Key;

/// Bounds of the update rate, in ticks per wall-clock second: Lab's limits of a UPS row.
constexpr unsigned slowest_update_rate = unsigned(kinetra_lab::slowest_ups),
                   fastest_update_rate = unsigned(kinetra_lab::fastest_ups);
static_assert(fastest_update_rate <= most_updates_per_second);
/// How long a rejected command stays on screen, in seconds.
constexpr double message_seconds = 4;
/// Screen height the fit keeps free for the toolbar and the HUD lines, in pixels, and the
/// share of the remaining viewport the floor fills.
constexpr float fit_reserved_height = 120, fit_fill = 0.9f;
/// Camera pan speed in screen pixels per second, so panning feels the same at every zoom.
constexpr float pan_speed = 400;
/// Longest frame time that still moves the camera its full distance, in seconds: after a
/// hitch the view does not jump.
constexpr double longest_pan_frame = 0.1;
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
    : seed_(seed), start_running_(running), updates_per_second_(updates_per_second) {
    if (updates_per_second < slowest_update_rate || updates_per_second > fastest_update_rate)
        throw std::invalid_argument("UPS must be in 1.." + std::to_string(fastest_update_rate));
}

bool FactoryController::load(const std::filesystem::path &path) {
    try {
        // Built aside, so a blueprint or scenario that fails leaves the loaded one intact.
        Simulation next(load_blueprint(path), seed_);
        auto scenario = load_scenario(path);
        if (scenario)
            apply_scenario(*scenario, next);
        simulation_ = std::move(next);
        scenario_ = std::move(scenario);
        restart_timer_ = {};
        // A scene's goals are set to be watched, so it plays at once; a floor waits for RUN.
        if (start_running_ || scenario_)
            simulation_->run();
        awaiting_start_ = !simulation_->running();
        simulation_->updates_per_second(updates_per_second_);
        selected_mover_.reset();
        selected_producer_.reset();
        clear_message();
        fit_pending_ = true;
        // A close_later() request was for the blueprint this load replaced.
        close_requested_ = false;
        return true;
    } catch (const std::exception &e) {
        report_error(e.what());
        return false;
    }
}

std::string_view FactoryController::description() const {
    return scenario_ ? std::string_view(scenario_->description) : std::string_view();
}

void FactoryController::report_error(const std::string &message) {
    message_ = message;
    message_remaining_ = 0;
    std::cerr << "i4sim: " << message_ << '\n';
}

void FactoryController::clear_message() {
    message_.clear();
    message_remaining_ = 0;
}

void FactoryController::show_for_a_while(std::string message) {
    message_ = std::move(message);
    message_remaining_ = message_seconds;
}

void FactoryController::close() {
    simulation_.reset();
    scenario_.reset();
    selected_mover_.reset();
    selected_producer_.reset();
    // The saved pause state belonged to this simulation; the next one starts fresh.
    modal_pause_ = {};
    close_requested_ = false;
}

bool FactoryController::begin_frame(double elapsed) {
    if (close_requested_)
        close();
    if (message_remaining_ > 0) {
        message_remaining_ = std::max(0.0, message_remaining_ - elapsed);
        if (message_remaining_ == 0)
            clear_message();
    }
    return loaded();
}

void FactoryController::suspend(bool open) {
    if (modal_pause_.update(open, !simulation_->running()))
        simulation_->pause();
    else
        simulation_->run();
}

void FactoryController::toggle_pause() {
    // A finished simulation ignores both and stays finished.
    if (simulation_->running())
        simulation_->pause();
    else
        simulation_->run();
    if (simulation_->running())
        awaiting_start_ = false;
}

void FactoryController::change_motion(const std::function<void(MotionSettings &)> &change) {
    auto settings = simulation_->motion_settings();
    change(settings);
    try {
        simulation_->configure_motion(settings);
        clear_message();
    } catch (const std::exception &e) {
        show_for_a_while(e.what());
    }
}

void FactoryController::change_step(MotionSettings settings, unsigned steps_per_second) {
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

void FactoryController::change_update_rate(bool faster) {
    const unsigned rate = simulation_->updates_per_second();
    simulation_->updates_per_second(faster ? (rate > fastest_update_rate / 2 ? fastest_update_rate : rate * 2)
                                           : std::max(slowest_update_rate, rate / 2));
}

void FactoryController::restart(bool running) {
    const auto motion = simulation_->motion_settings();
    Simulation fresh(simulation_->blueprint(), seed_);
    fresh.updates_per_second(simulation_->updates_per_second());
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
    if (running)
        simulation_->run();
    // Only R makes a paused restart wait for RUN (handle_keys); a scheduled replay of a
    // paused scene keeps the pause the operator chose.
    awaiting_start_ = false;
    selected_mover_.reset();
    selected_producer_.reset();
}

void FactoryController::restart_when_due() {
    if (!scenario_ || scenario_->repeat != ScenarioRepeat::restart || !restart_timer_.due(*simulation_))
        return;
    // A scheduled replay keeps the show's run state.
    restart(simulation_->running());
}

void FactoryController::fit(Camera2D &camera) {
    const auto size = simulation_->blueprint().dimension;
    camera.position = flip_y(size / 2);
    camera.pixels_per_unit =
        std::min(camera.viewport.x / size.x, (camera.viewport.y - fit_reserved_height) / size.y) * fit_fill;
    camera.pixels_per_unit = std::max(camera.pixels_per_unit, zoom_limits.minimum);
    fit_pending_ = false;
}

void FactoryController::update_camera(Camera2D &camera) {
    if (fit_pending_)
        fit(camera);
}

void FactoryController::handle_keys(const Input &input, Camera2D &camera) {
    if (input.hit(Key::p) || input.hit(Key::space))
        toggle_pause();
    if (input.hit(Key::r)) {
        // A scene restarts as it loads: running. A floor waits for RUN again.
        restart(scenario_.has_value());
        if (!loaded())
            return;
        awaiting_start_ = !simulation_->running();
    }
    if (input.hit(Key::g))
        simulation_->set_workload(!simulation_->workload());
    if (input.hit(Key::f)) {
        fit(camera);
        camera_locked_ = false;
    }
    const std::pair<Key, Layer> layer_keys[]{{Key::one, Layer::grid},     {Key::two, Layer::heatmap},
                                             {Key::three, Layer::paths},  {Key::four, Layer::forces},
                                             {Key::five, Layer::borders}, {Key::six, Layer::detection}};
    for (const auto &[key, layer] : layer_keys)
        if (input.hit(key))
            layers_.toggle(layer);
    if (input.hit(Key::q))
        change_update_rate(false);
    if (input.hit(Key::e))
        change_update_rate(true);
}

void FactoryController::pick(Vec2 point, bool toggle) {
    for (std::size_t i = 0; i < simulation_->fleet().movers.size(); ++i)
        if (bounds(simulation_->fleet().movers[i].body).overlaps({point, point})) {
            selected_mover_ = i;
            selected_producer_.reset();
            if (toggle)
                simulation_->toggle_mover(i);
            return;
        }
    // A producer is picked within its drawn symbol: half the larger cell side.
    const auto cell = simulation_->blueprint().cell_size;
    const float radius = std::max(cell.x, cell.y) / 2;
    for (std::size_t i = 0; i < simulation_->production().producers().size(); ++i)
        if (distance(point, simulation_->production().producers()[i].definition.position) <= radius) {
            selected_producer_ = i;
            if (toggle)
                simulation_->toggle_producer(i);
            return;
        }
    if (!toggle)
        selected_producer_.reset();
}

void FactoryController::handle_pointer(const Input &input, const Camera2D &camera) {
    if (!input.clicked && !input.right_clicked)
        return;
    if (awaiting_start() && start_button(camera.viewport).overlaps({input.mouse, input.mouse})) {
        if (input.clicked)
            toggle_pause();
        return;
    }
    const auto point = flip_y(camera.screen_to_world(input.mouse));
    const bool shift = input.down(Key::shift);
    if (shift && input.clicked && selected_mover_) {
        if (const auto result = simulation_->move_to(*selected_mover_, point))
            clear_message();
        else
            show_for_a_while(goal_rejection_message(*result.rejection));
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
    // Zero steps still clamp the zoom to its limits. The ZOOM row's steps are taken even
    // outside debug mode, so none is left over for the frame that switches it on.
    const bool wheel_zooms = panels.debug_mode && !panels.pointer_captured;
    kinetra::zoom(camera, (wheel_zooms ? input.wheel : 0) + zoom_.take_steps(), zoom_limits);
    zoom_.observe(camera);
    const Vec2 pan = kinetra_lab::direction(input);
    // Panning by hand takes the camera back from LOCKED.
    if (pan != Vec2{})
        camera_locked_ = false;
    camera.position += pan * kinetra::pan_step(camera, elapsed, pan_speed, longest_pan_frame);
    if (!panels.pointer_captured)
        handle_pointer(input, camera);
    // The forces are drawn in debug mode and listed by the inspector of a selected mover. The
    // kept steering shows another choice at once, also while paused.
    simulation_->keep_steering(true);
    simulation_->diagnose_forces(panels.debug_mode || selected_mover_.has_value());
    simulation_->record_aids(aided_movers(panels.debug_mode), selected_mover_);
    simulation_->advance(elapsed, tick_limit_);
    restart_when_due();
    update_trails(panels.debug_mode);
    if (camera_locked_ && selected_mover_ && *selected_mover_ < simulation_->fleet().movers.size()) {
        const auto &mover = simulation_->fleet().movers[*selected_mover_];
        camera.position =
            flip_y(lerp(mover.previous_position, mover.body.position, float(simulation_->interpolation())));
    }
}

AidedMovers FactoryController::aided_movers(bool debug_mode) const {
    if (!debug_mode || !layers_.selected(Layer::aids))
        return AidedMovers::none;
    return layers_.selected(Layer::all_movers) ? AidedMovers::all : AidedMovers::selected;
}

void FactoryController::update_trails(bool debug_mode) {
    const auto aided = aided_movers(debug_mode);
    const auto &movers = simulation_->fleet().movers;
    if (aided == AidedMovers::none || !layers_.selected(Layer::trail)) {
        trails_.clear();
        return;
    }
    trails_.resize(movers.size());
    // Drawn between the last two ticks: one tick back and the share of the next, or the last
    // tick itself while the scene stands (interpolation() is one then).
    const double time = (double(simulation_->ticks()) - 1 + simulation_->interpolation()) /
                        simulation_->motion_settings().steps_per_second;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        if (aided == AidedMovers::selected && selected_mover_ != i) {
            trails_[i].reset();
            continue;
        }
        auto &trail = trails_[i];
        if (!trail)
            trail.emplace(trail_seconds);
        trail->add(time, lerp(movers[i].previous_position, movers[i].body.position,
                              float(simulation_->interpolation())));
    }
}

kinetra::DebugEntry FactoryController::motion_check(std::string label, bool MotionSettings::*setting) {
    return {
        .label = std::move(label),
        .action = [this,
                   setting] { change_motion([setting](MotionSettings &m) { m.*setting = !(m.*setting); }); },
        .kind = kinetra::DebugEntryKind::check,
        .active = [this, setting] { return simulation_->motion_settings().*setting; },
        .depth = 1};
}

kinetra::DebugEntry FactoryController::motion_number(std::string label, std::function<std::string()> value,
                                                     std::function<void(MotionSettings &)> lower,
                                                     std::function<void(MotionSettings &)> raise) {
    return {.label = std::move(label),
            .value = std::move(value),
            .decrease = [this, lower = std::move(lower)] { change_motion(lower); },
            .increase = [this, raise = std::move(raise)] { change_motion(raise); },
            .depth = 1};
}

void FactoryController::add_simulation_entries(std::vector<kinetra::DebugEntry> &entries) {
    kinetra_lab::add_run_rows(entries, {.running = [this] { return simulation_->running(); },
                                        .toggle = [this] { toggle_pause(); },
                                        .single_tick = [this] { simulation_->single_step(); }});
    entries.push_back(kinetra::debug_rate(
        "UPS", [this] { return std::uint64_t(simulation_->updates_per_second()); },
        [this](std::uint64_t rate) { simulation_->updates_per_second(unsigned(rate)); }, slowest_update_rate,
        fastest_update_rate));
    entries.push_back(frame_rate_.entry());
    entries.push_back({.label = "WORKLOAD",
                       .action = [this] { simulation_->set_workload(!simulation_->workload()); },
                       .kind = kinetra::DebugEntryKind::check,
                       .active = [this] { return simulation_->workload(); },
                       .depth = 1});
}

void FactoryController::add_layer_entries(std::vector<kinetra::DebugEntry> &entries,
                                          const LayerColors &colors) {
    for (const auto &[label, layer] : layer_rows) {
        const Layer parent = parent_layer(layer);
        // As in Dotio, a layer lists its parts only while it is on.
        if (parent != layer && !layers_.selected(parent))
            continue;
        entries.push_back({.label = std::string(label),
                           .action = [this, layer] { layers_.toggle(layer); },
                           .kind = kinetra::DebugEntryKind::check,
                           .active = [this, layer] { return layers_.selected(layer); },
                           .depth = parent == layer ? 1 : 2,
                           .swatch = colors ? colors(layer) : std::nullopt});
    }
}

void FactoryController::add_motion_entries(std::vector<kinetra::DebugEntry> &entries) {
    const auto motion = [this]() -> const MotionSettings & { return simulation_->motion_settings(); };
    // Configuring motion replans every route, so choosing the value in effect only closes
    // the list.
    folds_.choices<SteeringProfile>(
        entries, {.label = "PROFILE",
                  .values = {SteeringProfile::improved, SteeringProfile::original,
                             SteeringProfile::experimental_rvo, SteeringProfile::reciprocal},
                  .name = profile_name,
                  .current = [motion] { return motion().profile; },
                  .choose =
                      [this, motion](SteeringProfile profile) {
                          if (motion().profile != profile)
                              change_motion([profile](MotionSettings &m) { m.profile = profile; });
                      }});
    folds_.choices<Planner>(
        entries, {.label = "PLANNER",
                  .values = {Planner::heat_astar, Planner::astar, Planner::off},
                  .name = planner_name,
                  .current = [motion] { return planner(motion()); },
                  .choose =
                      [this, motion](Planner choice) {
                          if (planner(motion()) != choice)
                              change_motion([choice](MotionSettings &m) { choose_planner(m, choice); });
                      }});
    entries.push_back(motion_check("RECOVERY", &MotionSettings::recovery));
    entries.push_back(motion_check("SAFETY STOP", &MotionSettings::safety_stop));
    entries.push_back(motion_number(
        "SPEED", [motion] { return number_text(motion().speed); },
        [](MotionSettings &m) { m.speed /= parameter_step; },
        [](MotionSettings &m) { m.speed *= parameter_step; }));
    entries.push_back(motion_number(
        "FORCE", [motion] { return number_text(motion().force); },
        [](MotionSettings &m) { m.force /= parameter_step; },
        [](MotionSettings &m) { m.force *= parameter_step; }));
    entries.push_back(motion_number(
        "HORIZON", [motion] { return number_text(motion().horizon); },
        [](MotionSettings &m) { step_horizon(m, -1); }, [](MotionSettings &m) { step_horizon(m, 1); }));
    // The step halves or doubles, and UPS with it; its own row, since change_motion keeps UPS.
    entries.push_back({.label = "STEP",
                       .value = [motion] { return std::to_string(motion().steps_per_second) + "/S"; },
                       .decrease =
                           [this] {
                               const auto settings = simulation_->motion_settings();
                               if (settings.steps_per_second / 2 >= coarsest_menu_step)
                                   change_step(settings, settings.steps_per_second / 2);
                           },
                       .increase =
                           [this] {
                               const auto settings = simulation_->motion_settings();
                               if (settings.steps_per_second * 2 <= finest_menu_step)
                                   change_step(settings, settings.steps_per_second * 2);
                           },
                       .depth = 1});
    entries.push_back({.label = "RESET PARAMETERS",
                       .action =
                           [this] {
                               auto settings = simulation_->motion_settings();
                               const MotionSettings defaults;
                               settings.speed = defaults.speed;
                               settings.force = defaults.force;
                               settings.horizon = defaults.horizon;
                               change_step(settings, defaults.steps_per_second);
                           },
                       .depth = 1});
}

void FactoryController::add_traffic_entries(std::vector<kinetra::DebugEntry> &entries) {
    entries.push_back(motion_check("CORRIDOR TRAFFIC", &MotionSettings::corridor_traffic));
    entries.push_back(motion_check("JUNCTION TRAFFIC", &MotionSettings::junction_traffic));
    entries.push_back(motion_check("PARKING TRAFFIC", &MotionSettings::parking_traffic));
    auto passing = motion_check("PREDICTIVE PASS", &MotionSettings::predictive_passing);
    // The legacy profiles keep the setting but ignore it; say so instead of hiding the row.
    // Entries are built anew after every change, so the value can be decided here.
    if (!supports_predictive_passing(simulation_->motion_settings().profile))
        passing.value = [] { return std::string("LEGACY"); };
    entries.push_back(std::move(passing));
    entries.push_back(motion_check("MAKE WAY", &MotionSettings::make_way));
    entries.push_back(motion_check("DEPARTURE CHECK", &MotionSettings::departure_check));
    auto right_of_way = motion_check("RIGHT OF WAY", &MotionSettings::right_of_way);
    if (!supports_right_of_way(simulation_->motion_settings().profile))
        right_of_way.value = [] { return std::string("LEGACY"); };
    entries.push_back(std::move(right_of_way));
}

std::vector<kinetra::DebugEntry> FactoryController::menu(const LayerColors &colors) {
    std::vector<kinetra::DebugEntry> entries;
    folds_.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                              {"LAYERS", [this, &colors](auto &rows) { add_layer_entries(rows, colors); }},
                              {"MOTION", [this](auto &rows) { add_motion_entries(rows); }},
                              {"TRAFFIC", [this](auto &rows) { add_traffic_entries(rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(zoom_));
    entries.push_back({.label = "FRAME SCENE", .action = [this] {
                           fit_pending_ = true;
                           camera_locked_ = false;
                       }});
    return entries;
}
} // namespace i4sim
