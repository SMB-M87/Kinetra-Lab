#include "i4sim/controller.h"
#include "i4sim/control/floor_draft.h"

#include "kinetra_lab/input.h"

#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace i4sim {
namespace {
using kinetra::Camera2D;
using kinetra::Input;
using kinetra::Key;
using kinetra::SceneCamera;

constexpr Vec2 start_button_size{200, 40};
constexpr float start_button_margin = 16;

}

const kinetra::Bindings<FactoryAction> &bindings() {
    static const kinetra::Bindings<FactoryAction> factory = [] {
        kinetra::Bindings<FactoryAction> result;
        result.move = {};
        result.pan = {};
        result.point = {};
        result.drag = {{}, {kinetra::MouseButton::left}};
        result[FactoryAction::restart] = {{{Key::r}}, {}};
        result[FactoryAction::report] = {{{Key::p}}, {}};
        result[FactoryAction::workload] = {{{Key::g}}, {}};
        result[FactoryAction::fit] = {{{Key::f}}, {}};
        result[FactoryAction::slower] = {{{Key::q}}, {}};
        result[FactoryAction::faster] = {{{Key::e}}, {}};
        result[FactoryAction::shift] = {{{Key::shift}}, {}};
        result[FactoryAction::hold] = {{}, {kinetra::MouseButton::right}};
        result[FactoryAction::grid] = {{{Key::one}}, {}};
        result[FactoryAction::reservations] = {{{Key::two}}, {}};
        result[FactoryAction::paths] = {{{Key::three}}, {}};
        result[FactoryAction::forces] = {{{Key::four}}, {}};
        result[FactoryAction::borders] = {{{Key::five}}, {}};
        result[FactoryAction::detection] = {{{Key::six}}, {}};
        result[FactoryAction::disrupt] = {{{Key::b}}, {}};
        result[FactoryAction::rush] = {{{Key::u}}, {}};
        result[FactoryAction::compare] = {{{Key::c}}, {}};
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
    case GoalRejection::aisle_closed:
        return "GOAL REJECTED: AISLE CLOSED";
    case GoalRejection::unreachable:
        break;
    }
    return "GOAL REJECTED: NO ROUTE";
}

kinetra::Aabb start_button(Vec2 viewport) {
    const float width = std::max(0.f, std::min(start_button_size.x, viewport.x - 2 * start_button_margin));
    const Vec2 size{width, start_button_size.y};
    const Vec2 corner = (viewport - size) / 2;
    return {corner, corner + size};
}

FactoryController::FactoryController(std::uint32_t seed, bool running, unsigned updates_per_second)
    : blueprint_(seed, running, updates_per_second) {
}

bool FactoryController::load(const std::filesystem::path &path) {
    return show_from_the_start(blueprint_.load(path));
}

bool FactoryController::run(const Blueprint &blueprint) {
    return show_from_the_start(blueprint_.run(blueprint));
}

bool FactoryController::continue_with(Blueprint floor) {
    const auto before = blueprint_.aside();
    const auto generation = blueprint_.generation();
    if (!blueprint_.continue_with(std::move(floor)))
        return false;
    if (blueprint_.generation() != generation)
        view_.forget_run();
    else
        view_.forget_selection();
    if (floor_size(simulation().blueprint()) != floor_size(before->blueprint()))
        view_.fit_later();
    return true;
}

bool FactoryController::show_from_the_start(bool loaded) {
    if (!loaded)
        return false;
    view_.forget_run();
    view_.fit_later();
    return true;
}

bool FactoryController::begin_frame(double elapsed) {
    if (!blueprint_.begin_frame(elapsed)) {
        view_.forget_selection();
        return false;
    }
    return true;
}

bool FactoryController::run_frame(double elapsed, const Input &input, Camera2D &camera, PanelState panels,
                                  kinetra::SceneView view) {
    if (!begin_frame(elapsed))
        return false;
    suspend(false);
    handle_input(elapsed, input, camera, panels, view);
    return true;
}

void FactoryController::restart() {
    blueprint_.restart();
    view_.forget_run();
}

void FactoryController::update_camera(Camera2D &camera, kinetra::SceneView settled) {
    if (loaded())
        view_.update_camera(camera, simulation().blueprint().dimension, settled, tallest_solid());
}

float FactoryController::tallest_solid() const {
    return solid_height(simulation().blueprint(), solid_share::producer);
}

void FactoryController::handle_keys(const FactoryActions &actions, Camera2D &camera,
                                    kinetra::SceneView settled) {
    const auto hit = [&actions](FactoryAction action) { return actions[action].started; };
    if (hit(FactoryAction::restart)) {
        restart();
        if (!loaded())
            return;
    }
    if (hit(FactoryAction::workload))
        blueprint_.simulation().set_workload(!simulation().workload());
    if (hit(FactoryAction::fit))
        view_.frame_scene_now(camera, simulation().blueprint().dimension, settled, tallest_solid());
    if (hit(FactoryAction::disrupt))
        if (const auto next = selected_disruption())
            disrupt(*next);
    if (hit(FactoryAction::rush))
        if (const auto next = selected_rush())
            disrupt(*next);
    const std::pair<FactoryAction, Layer> layer_actions[]{
        {FactoryAction::grid, Layer::grid},       {FactoryAction::reservations, Layer::reservations},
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

std::optional<Disruption> FactoryController::selected_disruption() const {
    if (!loaded())
        return std::nullopt;
    const auto next = [this](DisruptionKind kind, std::size_t target) {
        return Disruption{kind, target, !simulation().disrupted(kind, target)};
    };
    if (const auto aisle = view_.selected_aisle())
        return next(DisruptionKind::aisle_block, std::size_t(*aisle));
    if (const auto mover = view_.selected_mover())
        return next(DisruptionKind::mover_failure, *mover);
    if (const auto producer = view_.selected_producer())
        return next(DisruptionKind::producer_stop, *producer);
    return std::nullopt;
}

std::optional<Disruption> FactoryController::selected_rush() const {
    if (!loaded() || view_.selected_aisle())
        return std::nullopt;
    const auto mover = view_.selected_mover();
    if (!mover)
        return std::nullopt;
    const auto product = simulation().fleet().movers.at(*mover).product;
    if (!product || simulation().disrupted(DisruptionKind::rush_order, std::size_t(*product)))
        return std::nullopt;
    return Disruption{DisruptionKind::rush_order, std::size_t(*product), true};
}

std::vector<Disruption> FactoryController::selected_disruptions() const {
    std::vector<Disruption> result;
    if (const auto first = selected_disruption())
        result.push_back(*first);
    if (const auto rush = selected_rush())
        result.push_back(*rush);
    return result;
}

bool FactoryController::disrupt(Disruption disruption) {
    return loaded() && blueprint_.simulation().disrupt(disruption);
}

void FactoryController::pick(Vec2 at, const SceneCamera &eye, kinetra::Device device, bool toggle) {
    auto &simulation = blueprint_.simulation();
    const float minimum =
        device == kinetra::Device::touch ? kinetra::ui::touch_minimum(device, density_) : mouse_pick_pixels;
    if (const auto target = picked_target(simulation, eye, at, minimum)) {
        if (target->kind == DisruptionKind::mover_failure) {
            view_.select_mover(target->index);
            if (toggle)
                simulation.toggle_mover(target->index);
        } else {
            view_.select_producer(target->index);
            if (toggle)
                simulation.toggle_producer(target->index);
        }
        return;
    }
    if (toggle)
        return;
    if (view_.selected_producer() || view_.selected_aisle()) {
        view_.clear_selected_producer();
        view_.clear_selected_aisle();
        return;
    }
    if (view_.selected_mover())
        return;
    const auto &floor = simulation.floor_plan();
    const int cell = floor.grid().cell(pointed_floor(simulation, eye, at));
    if (!floor.aisle_origin(cell))
        return;
    const auto closed = floor.closed_aisles_at(floor.grid().center(cell));
    view_.select_aisle(closed.empty() ? cell : closed.back());
}

void FactoryController::handle_pointer(const FactoryActions &actions, const SceneCamera &eye,
                                       bool start_shown) {
    const bool clicked = actions.point.started;
    const bool right_clicked = actions[FactoryAction::hold].started;
    if (!clicked && !right_clicked)
        return;
    const Vec2 at = clicked ? actions.point.position : actions.mouse;
    if (start_shown && awaiting_start() && start_button(eye.camera().viewport).overlaps({at, at})) {
        if (clicked)
            blueprint_.toggle_pause();
        return;
    }
    const bool shift = actions[FactoryAction::shift].held;
    if (shift && clicked && view_.selected_mover()) {
        const Vec2 point = pointed_floor(simulation(), eye, at);
        if (const auto result = blueprint_.simulation().move_to(*view_.selected_mover(), point))
            clear_message();
        else
            blueprint_.show_for_a_while(goal_rejection_message(*result.rejection));
    } else {
        pick(at, eye, actions.device, right_clicked && !shift);
    }
}

void FactoryController::handle_input(double elapsed, const Input &input, Camera2D &camera, PanelState panels,
                                     kinetra::SceneView view) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    kinetra_lab::read_time_keys(input, time(), panels.debug_mode);
    density_ = input.density;
    read_ = kinetra::read_actions(input, bindings(), read_);
    handle_input(elapsed, read_, camera, panels, view);
}

void FactoryController::handle_input(double elapsed, const FactoryActions &actions, Camera2D &camera,
                                     PanelState panels, kinetra::SceneView view,
                                     std::optional<kinetra::SceneView> settled) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    const auto fitted_in = settled.value_or(view);
    update_camera(camera, fitted_in);
    handle_keys(actions, camera, fitted_in);
    if (!loaded())
        return;
    const bool wheel_zooms = panels.debug_mode && !panels.pointer_captured;
    const bool pans = actions.panning && (panels.world_drag || !panels.pointer_captured);
    view_.move_camera(camera, wheel_zooms ? actions.zoom : 0, pans ? actions.pan : Vec2{},
                      actions.point.position, view);
    if (!panels.pointer_captured)
        handle_pointer(actions, SceneCamera{camera, view}, panels.start_button);
    blueprint_.simulation().keep_steering(true);
    blueprint_.simulation().diagnose_forces(panels.debug_mode || view_.selected_mover().has_value());
    blueprint_.simulation().record_aids(view_.aided_movers(panels.debug_mode), view_.selected_mover());
    if (blueprint_.advance(elapsed)) {
        view_.forget_run();
        if (!loaded())
            return;
    }
    view_.update_trails(simulation(), panels.debug_mode);
    view_.follow_selected(camera, simulation());
}

std::vector<kinetra::DebugEntry> FactoryController::menu(const LayerColors &colors) {
    return menu_.entries(colors);
}
}
