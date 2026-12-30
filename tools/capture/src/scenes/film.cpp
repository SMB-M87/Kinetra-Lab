#include "capture/scenes/film.h"

#include "capture/stage.h"

#include "demo/scenario.h"
#include "launcher/applications.h"

#include <kinetra/view/input.h>

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace capture {
namespace {
using kinetra::Key;
using launcher::Variant;

constexpr int skate_frames = 415, skate_leap_frame = 245, rush_frames = 210;
constexpr double skate_wait_seconds = 0.75, skate_leap_seconds = 28.9, rush_wait_seconds = 11;
constexpr float rush_zoom = 34;

void riders(Stage &stage) {
    constexpr double skipped =
        skate_leap_seconds - skate_wait_seconds - double(skate_leap_frame) / Stage::film_fps;
    stage.film();
    stage.start(Variant::skatepark);
    stage.step();
    stage.press(Key::v);
    stage.wait(skate_wait_seconds);
    stage.record(skate_frames, [&stage](int frame) {
        if (frame == skate_leap_frame)
            stage.wait(skipped);
    });
    if (const auto status = stage.status(); !status.starts_with("Rider 1 |"))
        throw std::runtime_error("film-riders-clip lost the rider it follows: " + status);
}

void rush_hour(Stage &stage) {
    stage.film();
    stage.start(Variant::demo, static_cast<std::size_t>(demo::Scenario::rush_hour));
    stage.runtime().camera.pixels_per_unit = rush_zoom;
    stage.wait(rush_wait_seconds);
    stage.record(rush_frames, [](int) {});
}

Scene film(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, 1920, 1080, script, Gallery::film};
}
}

std::vector<Scene> film_scenes() {
    return {film("film-riders-clip", riders), film("film-rush-hour-clip", rush_hour)};
}
}
