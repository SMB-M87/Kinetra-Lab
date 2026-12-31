#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "demo/application.h"
#include "demo/debug/layers.h"
#include "demo/presentation/renderer.h"
#include "i4sim/presentation/detail/world_view.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/trail.h>

#include <optional>
#include <stdexcept>
#include <string_view>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr int a_glimpse = 22, a_look = 55;
constexpr float pushed_in = 0.88f;
constexpr float smaller_names = 4;
constexpr Vec2 picture{1920, 1080};

template <class Step, class Draw>
void push_in(Stage &stage, int pictures, const WorldStaging &from, const Step &step, const Draw &draw) {
    stage.film();
    stage.record_drawn(pictures, [&](int frame) {
        for (int part = 0; part < Stage::film_steps_per_frame; ++part)
            step();
        const float share = static_cast<float>(frame) / static_cast<float>(pictures - 1);
        draw(WorldStaging{from.view, from.middle, from.world_high * kinetra::lerp(1.f, pushed_in, share)});
    });
}

template <demo::Scenario scenario, int agents, int lead_seconds, int pictures, const WorldStaging &from>
void walkers(Stage &stage) {
    demo::Application walking(agents, capture_seed, scenario);
    kinetra::Camera2D camera;
    camera.position = from.middle;
    camera.viewport = picture;
    camera.pixels_per_unit = picture.y / from.world_high;
    const auto step = [&] {
        auto seen = camera;
        walking.advance(Stage::step_seconds, {}, seen, from.view);
    };
    for (int before = 0; before < lead_seconds * Stage::steps_per_second; ++before)
        step();
    push_in(stage, pictures, from, step, [&](const WorldStaging &staging) {
        auto &runtime = stage.runtime();
        runtime.camera.position = staging.middle;
        runtime.camera.pixels_per_unit = runtime.camera.viewport.y / staging.world_high;
        demo::render(runtime, walking, {}, {}, staging.view);
    });
}

template <int later, int pictures, const WorldStaging &from> void hunted(Stage &stage) {
    Chase chase;
    for (int before = 0; before < later; ++before)
        chase.step();
    push_in(
        stage, pictures, from, [&] { chase.step(); },
        [&](const WorldStaging &staging) { chase.draw(stage.runtime(), staging); });
}

template <int lead_seconds, int pictures, const WorldStaging &from> void hall(Stage &stage) {
    Hall floor(lead_seconds);
    push_in(
        stage, pictures, from, [&] { floor.step(); },
        [&](const WorldStaging &staging) { floor.draw(stage.runtime(), staging); });
}

template <int lead_seconds, int pictures, const WorldStaging &from> void daylight(Stage &stage) {
    Land land(lead_seconds);
    push_in(
        stage, pictures, from, [&] { land.step(); },
        [&](const WorldStaging &staging) { land.draw(stage.runtime(), staging); });
}

void last_moves(Stage &stage) {
    constexpr std::size_t moves = 55;
    constexpr int before_the_turn = 43;
    static constexpr WorldStaging beside_its_name{{}, {1.33f, 3.4f}, 8};
    Guess game(moves);
    for (int step = 0; step < before_the_turn; ++step)
        game.step();
    push_in(
        stage, a_glimpse, beside_its_name, [&] { game.step(); },
        [&](const WorldStaging &staging) {
            game.draw(stage.runtime(), {staging.middle, staging.world_high});
        });
}

constexpr WorldStaging round_the_pillar{kinetra::perspective_view, {0, -0.6f}, 9};
constexpr WorldStaging open_country{kinetra::perspective_view, {0, -14}, 40};
constexpr WorldStaging the_pack{Chase::round_the_player.view, {4, 1}, 15};
constexpr WorldStaging the_maze{Chase::round_the_player.view, {2, 0}, 24};
constexpr WorldStaging a_camp{Land::view, {14, -11}, 15};
constexpr WorldStaging the_camps{Land::view, {0, 2}, 34};

Scene world(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, 1920, 1080, script, Gallery::film};
}
}

Hall::Hall(double lead_seconds) : controller_(ClosedMachine::seed, true, i4sim_updates_per_second) {
    if (!controller_.run(numbered_floor("8640x4800.json")))
        throw std::runtime_error(controller_.message());
    while (simulation().time() < lead_seconds)
        step();
}

void Hall::step() {
    controller_.run_frame(Stage::step_seconds, {}, camera_, {.pointer_captured = false, .debug_mode = true});
}

void Hall::draw(kinetra::Runtime &runtime, const WorldStaging &staging) const {
    kinetra::Camera2D seen;
    seen.position = kinetra::flip_y(staging.middle);
    seen.viewport = runtime.camera.viewport * smaller_names;
    seen.pixels_per_unit = seen.viewport.y / staging.world_high;
    const kinetra::ui::Rect all{{}, runtime.camera.viewport};
    runtime.begin(i4sim::world_background);
    runtime.draw_into(all, seen, [&] {
        i4sim::draw_world(
            runtime, simulation(), i4sim::ViewLayers::none(), std::nullopt,
            [](std::size_t) -> const kinetra::Trail * { return nullptr; }, staging.view);
    });
    runtime.end();
}

std::vector<Scene> film_worlds() {
    return {world("film-world-demo-clip", walkers<demo::Scenario::swarm, 48, 7, a_glimpse, round_the_pillar>),
            world("film-world-dotio-clip", hunted<6740, a_glimpse, the_pack>),
            world("film-world-i4sim-clip", hall<Hall::busy_at, a_glimpse, Hall::seen_whole>),
            world("film-world-reversi-clip", last_moves),
            world("film-world-evo-clip", daylight<1730, a_glimpse, a_camp>),
            world("film-alone-demo-clip", walkers<demo::Scenario::terrain, 300, 12, a_look, open_country>),
            world("film-alone-dotio-clip", hunted<1000, a_look, the_maze>),
            world("film-alone-i4sim-clip", hall<Hall::busy_again_at, a_look, Hall::seen_aslant>),
            world("film-alone-evo-clip", daylight<1650, a_look, the_camps>)};
}
}
