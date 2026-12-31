#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include <kinetra/runtime/engine.h>

namespace capture {
namespace {
constexpr kinetra::Vec2 two_by_two{960, 1080};
constexpr float larger = 1.45f;
}

LeftAlone::LeftAlone() : menu_(launcher_choices()) {
    step();
}

void LeftAlone::step() {
    menu_.advance(Stage::step_seconds, {});
}

void LeftAlone::draw(kinetra::Runtime &runtime) const {
    kinetra::Camera2D narrow;
    narrow.viewport = two_by_two;
    const kinetra::Vec2 size = two_by_two * larger;
    runtime.begin();
    runtime.draw_into({(runtime.camera.viewport - size) / 2, size}, narrow, [&] { menu_.draw(runtime); });
    runtime.end();
}
}
