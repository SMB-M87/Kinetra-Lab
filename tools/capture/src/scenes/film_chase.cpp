#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"
#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>

#include <cstdint>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr std::uint32_t chase_seed = 67;
constexpr int hardest_strength = 4;
constexpr float near_a_turn = 30;
const dotio::math::GridEntry way_out{38, 38};

Vec2 way_to(dotio::Simulation &world, Vec2 goal) {
    const Vec2 here = world.get_player().body.position;
    const auto route = dotio::plan_route(world.grid(), here, goal);
    if (route.empty())
        return {};
    const bool turning = route.size() > 1 && kinetra::distance(route.front(), here) < near_a_turn;
    return kinetra::normalized(route[turning ? 1 : 0] - here);
}
}

Chase::Chase() : application_(chase_seed) {
    application_.debug = true;
    application_.invulnerable = true;
    application_.layers = {};
    application_.simulation().enemy_tuning().strength = hardest_strength;
    camera_.viewport = {1920, 1080};
    camera_.pixels_per_unit = dotio::initial_zoom;
    for (int step = 0; step < static_cast<int>(lead_seconds * Stage::steps_per_second); ++step)
        this->step();
}

void Chase::step() {
    auto &world = application_.simulation();
    dotio::Commands commands;
    commands.direction = kinetra::flip_y(way_to(world, world.place_of(way_out)));
    application_.advance(Stage::step_seconds, commands, camera_);
}

void Chase::draw(kinetra::Runtime &runtime, const WorldStaging &staging) {
    runtime.camera.position = camera_.position + staging.middle;
    runtime.camera.pixels_per_unit = runtime.camera.viewport.y / staging.world_high;
    dotio::render_world(runtime, application_, staging.view);
    runtime.end();
}
}
