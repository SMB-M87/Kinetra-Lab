#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/detail/world_view.h"

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/trail.h>

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>

namespace capture {
namespace {
constexpr float route_pixels = 9;
constexpr kinetra::Color given_up_color{1, 0.23f, 0.19f, 0.75f};
constexpr float wider_lines = 1.8f;
constexpr std::size_t letters = 26;

std::string letter_of(std::size_t machine) {
    const auto letter = std::string(1, static_cast<char>('A' + machine % letters));
    return machine < letters ? letter : letter + std::to_string(machine / letters);
}
}

void draw_floor_with_routes(kinetra::Runtime &runtime, const i4sim::Simulation &simulation,
                            const WorldStaging &staging) {
    kinetra::Camera2D seen;
    seen.position = kinetra::flip_y(staging.middle);
    seen.viewport = runtime.camera.viewport / wider_lines;
    seen.pixels_per_unit = seen.viewport.y / staging.world_high;
    runtime.draw_into({{}, runtime.camera.viewport}, seen, [&] {
        i4sim::draw_world(
            runtime, simulation, {{i4sim::Layer::paths, i4sim::Layer::routes}}, std::nullopt,
            [](std::size_t) -> const kinetra::Trail * { return nullptr; }, staging.view);
    });
}

i4sim::Blueprint numbered_floor(std::string_view blueprint) {
    auto floor = i4sim::load_blueprint(i4sim::default_blueprint_directory() / blueprint);
    std::size_t robot = 0, machine = 0;
    for (auto &mover : floor.movers)
        mover.id = std::to_string(++robot);
    for (auto &producer : floor.producers)
        producer.id = letter_of(machine++);
    return floor;
}

ClosedMachine::ClosedMachine() : controller_(seed, true, i4sim_updates_per_second) {
    if (!controller_.run(numbered_floor()))
        throw std::runtime_error(controller_.message());
    while (simulation().time() < lead_seconds)
        step();
}

void ClosedMachine::step(double speed) {
    controller_.run_frame(Stage::step_seconds * speed, {}, camera_,
                          {.pointer_captured = false, .debug_mode = true});
}

std::vector<std::size_t> ClosedMachine::on_the_way() const {
    std::vector<std::size_t> found;
    const auto &production = simulation().production();
    for (const auto &product : production.products())
        if (product.producer == machine && product.mover &&
            production.producers()[machine].product != product.id)
            found.push_back(*product.mover);
    std::ranges::sort(found);
    return found;
}

std::vector<std::size_t> ClosedMachine::at_its_door() const {
    const auto &definition = simulation().production().producers()[machine].definition;
    const auto door = simulation().floor_plan().processing_goal(definition.processing_position);
    auto found = on_the_way();
    std::erase_if(found, [&](std::size_t index) {
        const auto route = simulation().fleet().movers[index].route.route();
        return route.empty() || kinetra::distance(route.back(), door) > 1;
    });
    return found;
}

void ClosedMachine::close() {
    sent_away_ = on_the_way();
    turned_ = at_its_door();
    for (const auto index : turned_) {
        const auto &mover = simulation().fleet().movers[index];
        const auto route = mover.route.route();
        given_up_.emplace_back(1, mover.body.position);
        given_up_.back().insert(given_up_.back().end(), route.begin(), route.end());
    }
    if (!controller_.disrupt({i4sim::DisruptionKind::producer_stop, machine, true}))
        throw std::logic_error("The film closes a machine that cannot be closed");
}

double ClosedMachine::speed(int picture) {
    return kinetra::lerp(1.f, static_cast<float>(slowest),
                         kinetra::smoothstep(static_cast<float>(picture - closes_in) /
                                             static_cast<float>(slowed_in - closes_in)));
}

WorldStaging ClosedMachine::seen_in(int picture) {
    const float share = static_cast<float>(picture) / static_cast<float>(pictures - 1);
    return {around_the_machine.view, around_the_machine.middle,
            kinetra::lerp(around_the_machine.world_high, nearer, share)};
}

kinetra::Vec2 ClosedMachine::draw(kinetra::Runtime &runtime, const WorldStaging &staging) const {
    runtime.camera.position = kinetra::flip_y(staging.middle);
    runtime.camera.pixels_per_unit = runtime.camera.viewport.y / staging.world_high;
    runtime.begin(i4sim::world_background);
    draw_floor_with_routes(runtime, simulation(), staging);
    if (plans_shown_) {
        const auto scene = runtime.scene(staging.view);
        const auto on_floor = [](kinetra::Vec2 point) { return kinetra::flip_y(point); };
        for (const auto &route : given_up_)
            kinetra::draw_debug_route(runtime, route.front(), std::span(route).subspan(1), route_pixels,
                                      given_up_color, on_floor);
        for (const auto index : turned_.empty() ? at_its_door() : turned_) {
            const auto &mover = simulation().fleet().movers[index];
            const auto at = kinetra::lerp(mover.previous_position, mover.body.position,
                                          static_cast<float>(simulation().interpolation()));
            kinetra::draw_debug_route(runtime, at, mover.route.route(), route_pixels,
                                      i4sim::mover_color::selection, on_floor);
        }
    }
    runtime.end();
    const auto place = simulation().production().producers()[machine].definition.position;
    return kinetra::SceneCamera{runtime.camera, staging.view}
        .screen(kinetra::at_height(kinetra::flip_y(place), 0))
        .value();
}
}
