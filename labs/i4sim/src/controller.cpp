#include "i4sim/controller.h"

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
        result[FactoryAction::heatmap] = {{{Key::two}}, {}};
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
    if (!blueprint_.load(path))
        return false;
    view_.forget_selection();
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

bool FactoryController::run_frame(double elapsed, const Input &input, Camera2D &camera, PanelState panels) {
    if (!begin_frame(elapsed))
        return false;
    suspend(false);
    handle_input(elapsed, input, camera, panels);
    return true;
}

void FactoryController::restart() {
    blueprint_.restart();
    view_.forget_selection();
}

void FactoryController::update_camera(Camera2D &camera) {
    if (loaded())
        view_.update_camera(camera, simulation().blueprint().dimension);
}

void FactoryController::handle_keys(const FactoryActions &actions, Camera2D &camera) {
    const auto hit = [&actions](FactoryAction action) { return actions[action].started; };
    if (hit(FactoryAction::restart)) {
        restart();
        if (!loaded())
            return;
    }
    if (hit(FactoryAction::workload))
        blueprint_.simulation().set_workload(!simulation().workload());
    if (hit(FactoryAction::fit))
        view_.frame_scene_now(camera, simulation().blueprint().dimension);
    if (hit(FactoryAction::disrupt))
        if (const auto next = selected_disruption())
            disrupt(*next);
    if (hit(FactoryAction::rush))
        if (const auto next = selected_rush())
            disrupt(*next);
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

kinetra::ui::Rect target_screen_box(const Simulation &simulation, const Camera2D &camera, DisruptionKind kind,
                                    std::size_t target) {
    Vec2 low, high;
    const auto mover_box = [&](std::size_t index) {
        const auto box = bounds(simulation.fleet().movers.at(index).body);
        low = box.min;
        high = box.max;
    };
    switch (kind) {
    case DisruptionKind::mover_failure:
        mover_box(target);
        break;
    case DisruptionKind::producer_stop: {
        const auto cell = simulation.blueprint().cell_size;
        const float half = std::max(cell.x, cell.y) / 2;
        const auto center = simulation.production().producers().at(target).definition.position;
        low = center - Vec2{half, half};
        high = center + Vec2{half, half};
        break;
    }
    case DisruptionKind::aisle_block: {
        const auto box = simulation.floor_plan().aisle_bounds(int(target));
        low = box.min;
        high = box.max;
        break;
    }
    case DisruptionKind::rush_order: {
        const auto &movers = simulation.fleet().movers;
        const auto carrier = std::ranges::find(movers, std::optional<std::uint64_t>(target), &Mover::product);
        if (carrier == movers.end())
            return {};
        mover_box(std::size_t(carrier - movers.begin()));
        break;
    }
    }
    const Vec2 a = camera.world_to_screen(flip_y(low)), b = camera.world_to_screen(flip_y(high));
    const Vec2 corner{std::min(a.x, b.x), std::min(a.y, b.y)};
    return {corner, Vec2{std::max(a.x, b.x), std::max(a.y, b.y)} - corner};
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

void FactoryController::pick(Vec2 at, const Camera2D &camera, kinetra::Device device, bool toggle) {
    auto &simulation = blueprint_.simulation();
    const auto &movers = simulation.fleet().movers;
    const auto &producers = simulation.production().producers();
    std::vector<kinetra::ui::Rect> rects;
    rects.reserve(movers.size() + producers.size());
    for (std::size_t i = 0; i < movers.size(); ++i)
        rects.push_back(target_screen_box(simulation, camera, DisruptionKind::mover_failure, i));
    for (std::size_t i = 0; i < producers.size(); ++i)
        rects.push_back(target_screen_box(simulation, camera, DisruptionKind::producer_stop, i));
    const float minimum =
        device == kinetra::Device::touch ? kinetra::ui::touch_minimum(device, density_) : mouse_pick_pixels;
    const auto hit = kinetra::ui::touch_hit(rects, at, minimum);
    if (hit && *hit < movers.size()) {
        view_.select_mover(*hit);
        if (toggle)
            simulation.toggle_mover(*hit);
        return;
    }
    if (hit) {
        const auto index = *hit - movers.size();
        view_.select_producer(index);
        if (toggle)
            simulation.toggle_producer(index);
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
    const int cell = floor.grid().cell(flip_y(camera.screen_to_world(at)));
    if (!floor.aisle_origin(cell))
        return;
    const auto closed = floor.closed_aisles_at(floor.grid().center(cell));
    view_.select_aisle(closed.empty() ? cell : closed.back());
}

void FactoryController::handle_pointer(const FactoryActions &actions, const Camera2D &camera,
                                       bool start_shown) {
    const bool clicked = actions.point.started;
    const bool right_clicked = actions[FactoryAction::hold].started;
    if (!clicked && !right_clicked)
        return;
    const Vec2 at = clicked ? actions.point.position : actions.mouse;
    if (start_shown && awaiting_start() && start_button(camera.viewport).overlaps({at, at})) {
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
        pick(at, camera, actions.device, right_clicked && !shift);
    }
}

void FactoryController::handle_input(double elapsed, const Input &input, Camera2D &camera,
                                     PanelState panels) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    kinetra_lab::read_time_keys(input, time(), panels.debug_mode);
    density_ = input.density;
    read_ = kinetra::read_actions(input, bindings(), read_);
    handle_input(elapsed, read_, camera, panels);
}

void FactoryController::handle_input(double elapsed, const FactoryActions &actions, Camera2D &camera,
                                     PanelState panels) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    update_camera(camera);
    handle_keys(actions, camera);
    if (!loaded())
        return;
    const bool wheel_zooms = panels.debug_mode && !panels.pointer_captured;
    const bool pans = actions.panning && (panels.world_drag || !panels.pointer_captured);
    view_.move_camera(camera, wheel_zooms ? actions.zoom : 0, pans ? actions.pan : Vec2{});
    if (!panels.pointer_captured)
        handle_pointer(actions, camera, panels.start_button);
    blueprint_.simulation().keep_steering(true);
    blueprint_.simulation().diagnose_forces(panels.debug_mode || view_.selected_mover().has_value());
    blueprint_.simulation().record_aids(view_.aided_movers(panels.debug_mode), view_.selected_mover());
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
}
