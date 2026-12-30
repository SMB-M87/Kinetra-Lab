#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "evo/configuration.h"
#include "evo/graduates.h"

#include <kinetra/runtime/engine.h>

#include <cstdint>

namespace capture {
namespace {
constexpr std::uint32_t night_seed = 54;

evo::World family() {
    return {evo::regions_settings(evo::Region::meadow), night_seed,
            evo::graduate_founders(evo::stored_schools())};
}
}

Night::Night() : memory_(std::make_shared<kinetra_lab::GuideMemory>()) {
    auto world = family();
    while (world.seconds() < lead_seconds)
        world.tick();
    session_ = evo::create_session(std::move(world), memory_);
    session_->run_every_due_tick();
    memory_->chosen_view->mode = round_the_fire.view.mode;
    for (int tick = 0; tick < Stage::steps_per_second; ++tick)
        step();
}

void Night::step() {
    session_->advance(Stage::step_seconds, {}, camera_);
}

void Night::draw(kinetra::Runtime &runtime, const WorldStaging &staging) {
    const auto window = runtime.camera.viewport;
    camera_.viewport = window * 2;
    camera_.position = staging.middle;
    camera_.pixels_per_unit = window.y / staging.world_high;
    runtime.begin();
    runtime.draw_into({window / -2, window * 2}, camera_, [&] { session_->render(runtime); });
    runtime.end();
}
}
