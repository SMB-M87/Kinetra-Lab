#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "launcher/attract.h"

#include <kinetra/runtime/engine.h>

#include <stdexcept>

namespace capture {
namespace {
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
    if (attract_.session())
        attract_.draw(runtime);
    else
        menu_.draw(runtime);
}
}
