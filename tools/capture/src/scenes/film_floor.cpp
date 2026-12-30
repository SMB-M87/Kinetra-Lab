#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/detail/world_view.h"

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/trail.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace capture {
namespace {
constexpr float route_pixels = 6;

i4sim::Blueprint numbered_floor() {
    auto floor = i4sim::load_blueprint(i4sim::default_blueprint_directory() / i4sim_capture_blueprint);
    std::size_t robot = 0, machine = 0;
    for (auto &mover : floor.movers)
        mover.id = std::to_string(++robot);
    for (auto &producer : floor.producers)
        producer.id = std::string(1, static_cast<char>('A' + machine++));
    return floor;
}
}

ClosedMachine::ClosedMachine() : controller_(seed, true, i4sim_updates_per_second) {
    if (!controller_.run(numbered_floor()))
        throw std::runtime_error(controller_.message());
    while (simulation().time() < lead_seconds)
        step();
}

void ClosedMachine::step() {
    controller_.run_frame(Stage::step_seconds, {}, camera_, {.pointer_captured = false, .debug_mode = true});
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
    if (!controller_.disrupt({i4sim::DisruptionKind::producer_stop, machine, true}))
        throw std::logic_error("The film closes a machine that cannot be closed");
}

void ClosedMachine::draw(kinetra::Runtime &runtime, const WorldStaging &staging) const {
    runtime.camera.position = kinetra::flip_y(staging.middle);
    runtime.camera.pixels_per_unit = runtime.camera.viewport.y / staging.world_high;
    runtime.begin(i4sim::world_background);
    i4sim::draw_world(
        runtime, simulation(), i4sim::ViewLayers::none(), std::nullopt,
        [](std::size_t) -> const kinetra::Trail * { return nullptr; }, staging.view);
    {
        const auto scene = runtime.scene(staging.view);
        for (const auto index : sent_away_.empty() ? on_the_way() : sent_away_) {
            const auto &mover = simulation().fleet().movers[index];
            kinetra::draw_debug_route(runtime, mover.body.position, mover.route.route(), route_pixels,
                                      i4sim::mover_color::selection,
                                      [](kinetra::Vec2 point) { return kinetra::flip_y(point); });
        }
    }
    runtime.end();
}
}
