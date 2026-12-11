#include "i4sim/controller.h"

#include "kinetra_lab/input.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
using kinetra::Camera2D;
using kinetra::Input;
using kinetra::Key;

/// Size of the RUN button in screen pixels, the margin it keeps from the viewport's sides, and
/// its top: below the 24-pixel toolbar, in the band the camera fit keeps free above the floor.
constexpr Vec2 start_button_size{200, 40};
constexpr float start_button_margin = 16, start_button_top = 30;

} // namespace

const kinetra::Bindings<FactoryAction> &bindings() {
    static const kinetra::Bindings<FactoryAction> factory = [] {
        kinetra::Bindings<FactoryAction> result;
        result.move = kinetra_lab::bindings().move;
        result[FactoryAction::restart] = {{{Key::r}}, {}};
        result[FactoryAction::workload] = {{{Key::g}}, {}};
        result[FactoryAction::fit] = {{{Key::f}}, {}};
        result[FactoryAction::slower] = {{{Key::q}}, {}};
        result[FactoryAction::faster] = {{{Key::e}}, {}};
        result[FactoryAction::shift] = {{{Key::shift}}, {}};
        result[FactoryAction::hold] = {{}, {kinetra::MouseButton::right}};
        result[FactoryAction::grid] = {{{Key::one}}, {}};
        result[FactoryAction::heatmap] = {{{Key::two}}, {}};
        result[FactoryAction::paths] = {{{Key::three}}, {}};
        result[FactoryAction::forces] = {{{Key::four}}, {}};
        result[FactoryAction::borders] = {{{Key::five}}, {}};
        result[FactoryAction::detection] = {{{Key::six}}, {}};
        return result;
    }();
    return factory;
}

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

bool FactoryController::run_frame(double elapsed, const Input &input, Camera2D &camera, PanelState panels) {
    if (!begin_frame(elapsed))
        return false;
    suspend(false);
    handle_input(elapsed, input, camera, panels);
    return true;
}

void FactoryController::update_camera(Camera2D &camera) {
    // The fit reads the floor; a call without a blueprint, which the contract excludes,
    // leaves the camera alone.
    if (loaded())
        view_.update_camera(camera, simulation().blueprint().dimension);
}

void FactoryController::handle_keys(const FactoryActions &actions, Camera2D &camera) {
    const auto hit = [&actions](FactoryAction action) { return actions[action].started; };
    if (hit(FactoryAction::restart)) {
        blueprint_.restart();
        view_.forget_selection();
        if (!loaded())
            return;
    }
    if (hit(FactoryAction::workload))
        blueprint_.simulation().set_workload(!simulation().workload());
    if (hit(FactoryAction::fit))
        view_.frame_scene_now(camera, simulation().blueprint().dimension);
    const std::pair<FactoryAction, Layer> layer_actions[]{
        {FactoryAction::grid, Layer::grid},       {FactoryAction::heatmap, Layer::heatmap},
        {FactoryAction::paths, Layer::paths},     {FactoryAction::forces, Layer::forces},
        {FactoryAction::borders, Layer::borders}, {FactoryAction::detection, Layer::detection}};
    for (const auto &[action, layer] : layer_actions)
        if (hit(action))
            view_.toggle_layer(layer);
    if (hit(FactoryAction::slower))
        blueprint_.halve_update_rate();
    if (hit(FactoryAction::faster))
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

void FactoryController::handle_pointer(const FactoryActions &actions, const Camera2D &camera) {
    // The left click or a tap at the pointer; the right click at the mouse.
    const bool clicked = actions.point.started;
    const bool right_clicked = actions[FactoryAction::hold].started;
    if (!clicked && !right_clicked)
        return;
    const Vec2 at = clicked ? actions.point.position : actions.mouse;
    if (awaiting_start() && start_button(camera.viewport).overlaps({at, at})) {
        if (clicked)
            blueprint_.toggle_pause();
        return;
    }
    const auto point = flip_y(camera.screen_to_world(at));
    const bool shift = actions[FactoryAction::shift].held;
    if (shift && clicked && view_.selected_mover()) {
        if (const auto result = blueprint_.simulation().move_to(*view_.selected_mover(), point))
            clear_message();
        else
            blueprint_.show_for_a_while(goal_rejection_message(*result.rejection));
    } else {
        // Shift+right-click inspects in Dotio, so here it selects without holding or blocking.
        pick(point, right_clicked && !shift);
    }
}

void FactoryController::handle_input(double elapsed, const Input &input, Camera2D &camera,
                                     PanelState panels) {
    // The overload below rejects the same values, but only after the time keys were applied.
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    kinetra_lab::read_time_keys(input, time());
    handle_input(elapsed, kinetra::read_actions(input, bindings()), camera, panels);
}

void FactoryController::handle_input(double elapsed, const FactoryActions &actions, Camera2D &camera,
                                     PanelState panels) {
    // Simulation::advance rejects the same values, but only after the input was applied.
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    update_camera(camera);
    handle_keys(actions, camera);
    if (!loaded())
        return;
    // The ZOOM row's steps are taken even outside debug mode, so none is left over for the
    // frame that switches it on.
    const bool wheel_zooms = panels.debug_mode && !panels.pointer_captured;
    view_.move_camera(camera, wheel_zooms ? actions.zoom : 0, actions.move, elapsed);
    if (!panels.pointer_captured)
        handle_pointer(actions, camera);
    // The forces are drawn in debug mode and listed by the inspector of a selected mover. The
    // kept steering shows another choice at once, also while paused.
    blueprint_.simulation().keep_steering(true);
    blueprint_.simulation().diagnose_forces(panels.debug_mode || view_.selected_mover().has_value());
    blueprint_.simulation().record_aids(view_.aided_movers(panels.debug_mode), view_.selected_mover());
    // A replay of a restarting scene is a new simulation; one that failed closed the
    // blueprint, so the frame ends with nothing of it left to read.
    if (blueprint_.advance(elapsed)) {
        view_.forget_selection();
        if (!loaded())
            return;
    }
    view_.update_trails(simulation(), panels.debug_mode);
    view_.follow_selected(camera, simulation());
}

std::vector<kinetra::DebugEntry> FactoryController::menu(const LayerColors &colors) {
    return menu_.entries(colors);
}
} // namespace i4sim
