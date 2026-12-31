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
constexpr std::size_t letters = 26;

std::string letter_of(std::size_t machine) {
    const auto letter = std::string(1, static_cast<char>('A' + machine % letters));
    return machine < letters ? letter : letter + std::to_string(machine / letters);
}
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

void ClosedMachine::close() {
    sent_away_ = on_the_way();
    if (!sent_away_.empty()) {
        const auto &mover = simulation().fleet().movers[sent_away_.front()];
        const auto route = mover.route.route();
        given_up_.assign(1, mover.body.position);
        given_up_.insert(given_up_.end(), route.begin(), route.end());
    }
    if (!controller_.disrupt({i4sim::DisruptionKind::producer_stop, machine, true}))
        throw std::logic_error("The film closes a machine that cannot be closed");
}

kinetra::Vec2 ClosedMachine::draw(kinetra::Runtime &runtime, const WorldStaging &staging) const {
    runtime.camera.position = kinetra::flip_y(staging.middle);
    runtime.camera.pixels_per_unit = runtime.camera.viewport.y / staging.world_high;
    runtime.begin(i4sim::world_background);
    i4sim::draw_world(
        runtime, simulation(), i4sim::ViewLayers::none(), std::nullopt,
        [](std::size_t) -> const kinetra::Trail * { return nullptr; }, staging.view);
    {
        const auto scene = runtime.scene(staging.view);
        const auto on_floor = [](kinetra::Vec2 point) { return kinetra::flip_y(point); };
        if (!given_up_.empty())
            kinetra::draw_debug_route(runtime, given_up_.front(), std::span(given_up_).subspan(1),
                                      route_pixels, given_up_color, on_floor);
        const auto heading = sent_away_.empty() ? on_the_way() : sent_away_;
        if (!heading.empty()) {
            const auto &mover = simulation().fleet().movers[heading.front()];
            kinetra::draw_debug_route(runtime, mover.body.position, mover.route.route(), route_pixels,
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
