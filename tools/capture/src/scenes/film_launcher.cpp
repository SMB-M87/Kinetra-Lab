#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "launcher/attract.h"

#include <kinetra/runtime/engine.h>

#include <stdexcept>

namespace capture {
namespace {
constexpr kinetra::Vec2 two_by_two{960, 1080};
constexpr float larger = 1.5f;

kinetra::AttractMode launcher_attract() {
    const auto options = capture_options();
    return kinetra::AttractMode(launcher::attract(options, launcher::applications(options)));
}
}

LeftAlone::LeftAlone() : menu_(launcher_choices()), attract_(launcher_attract()) {
    step();
}

void LeftAlone::step() {
    menu_.advance(Stage::step_seconds, {});
    if (auto *dotio = dynamic_cast<launcher::PlayedDotio *>(attract_.session()))
        dotio->game().run_every_due_tick();
    else
        run_every_due_tick(attract_.session());
    attract_.step(Stage::step_seconds, {}, viewport_);
}

void LeftAlone::wait_for(std::size_t scene) {
    constexpr int longest = 180 * Stage::steps_per_second;
    for (int step = 0; attract_.scene() != scene; ++step) {
        if (step == longest)
            throw std::runtime_error("The launcher left alone never plays the scene the film waits for");
        this->step();
    }
}

void LeftAlone::draw(kinetra::Runtime &runtime) {
    viewport_ = runtime.camera.viewport;
    if (attract_.session()) {
        attract_.draw(runtime);
        return;
    }
    kinetra::Camera2D narrow;
    narrow.viewport = two_by_two;
    const kinetra::Vec2 size = two_by_two * larger;
    runtime.begin();
    runtime.draw_into({(viewport_ - size) / 2, size}, narrow, [&] { menu_.draw(runtime); });
    runtime.end();
}
}
