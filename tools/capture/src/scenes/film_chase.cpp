#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"
#include "dotio/picking.h"
#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>

#include <array>
#include <cstdint>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr std::uint32_t chase_seed = 36;
constexpr float near_a_corner = 80, near_a_turn = 30;
const std::array<dotio::math::GridEntry, 4> round_the_green{{{83, 101}, {84, 111}, {93, 111}, {92, 101}}};
constexpr kinetra::Color aim_color{1, 0.8f, 0.16f};
constexpr float aim_pixels = 9, ring_pixels = 10;

Vec2 way_to(dotio::Simulation &world, Vec2 goal) {
    const Vec2 here = world.get_player().body.position;
    const auto route = dotio::plan_route(world.grid(), here, goal);
    if (route.empty())
        return {};
    const bool turning = route.size() > 1 && kinetra::distance(route.front(), here) < near_a_turn;
    return kinetra::normalized(route[turning ? 1 : 0] - here);
}

Chase::Aim aim_of(const dotio::Arrow &arrow, const dotio::Player &player, Vec2 offset, double now) {
    const Vec2 apart = arrow.body.position - player.body.position;
    const Vec2 closing = arrow.body.velocity - player.body.velocity;
    const float ticks = -kinetra::dot(apart, closing) / kinetra::dot(closing, closing);
    const Vec2 from = arrow.body.position + offset;
    return {from, from + arrow.body.velocity * ticks, now, now + double(ticks)};
}
}

Chase::Chase() : application_(chase_seed, dotio::Difficulty::hard) {
    application_.debug = true;
    application_.invulnerable = true;
    camera_.viewport = {1920, 1080};
    camera_.pixels_per_unit = dotio::initial_zoom;
    for (int step = 0; step < static_cast<int>(lead_seconds * Stage::steps_per_second); ++step)
        this->step();
}

void Chase::step(double speed) {
    auto &world = application_.simulation();
    if (kinetra::distance(world.place_of(round_the_green[corner_]), world.get_player().body.position) <
        near_a_corner)
        corner_ = (corner_ + 1) % round_the_green.size();
    dotio::Commands commands;
    commands.direction = kinetra::flip_y(way_to(world, world.place_of(round_the_green[corner_])));
    std::vector<bool> flying;
    for (const auto &arrow : world.get_arrows())
        flying.push_back(arrow.is_active);
    application_.advance(Stage::step_seconds * speed, commands, camera_);
    follow_arrows(flying);
}

void Chase::follow_arrows(const std::vector<bool> &flying) {
    auto &world = application_.simulation();
    const double now = double(application_.ticks_total());
    std::erase_if(aims_, [&](const Aim &aim) { return aim.arrives < now; });
    std::size_t slot = 0;
    for (const auto &arrow : world.get_arrows()) {
        if (arrow.is_active && !flying.at(slot))
            aims_.push_back(aim_of(arrow, world.get_player(), world.world_offset(), now));
        ++slot;
    }
}

Vec2 Chase::draw(kinetra::Runtime &runtime, const WorldStaging &staging) {
    runtime.camera.position = camera_.position + staging.middle;
    runtime.camera.pixels_per_unit = runtime.camera.viewport.y / staging.world_high;
    application_.debug = false;
    dotio::render_world(runtime, application_, staging.view);
    application_.debug = true;
    const kinetra::ScopedCameraShift follow(runtime.camera, dotio::drawn_camera_shift(application_));
    const dotio::PresentedPositions presented(application_);
    const auto &player = application_.simulation().get_player().body;
    const kinetra::SceneCamera eye{runtime.camera, staging.view};
    farthest_ring_.reset();
    if (aim_shown_) {
        const auto scene = runtime.scene(staging.view);
        const auto where_arrows_fly = runtime.raised(dotio::solid_height::enemy / 2);
        const Vec2 offset = application_.simulation().world_offset();
        const float radius = dotio::world_length(player.radius);
        float farthest = 0;
        for (const auto &aim : aims_) {
            const Vec2 from = dotio::to_world(aim.from - offset), at = dotio::to_world(aim.at - offset);
            const Vec2 edge = at - kinetra::normalized(at - from) * radius;
            runtime.renderer().line(from, edge, runtime.camera.world_length(aim_pixels), aim_color);
            runtime.renderer().ellipse_outline(at, {radius, radius}, 0,
                                               runtime.camera.world_length(ring_pixels), aim_color);
            if (const float ahead = kinetra::distance(at, dotio::to_world(player.position));
                ahead > farthest) {
                farthest = ahead;
                farthest_ring_ = eye.screen(kinetra::at_height(at, dotio::solid_height::enemy / 2));
            }
        }
    }
    runtime.end();
    return eye.screen(kinetra::at_height(dotio::to_world(player.position), 0)).value();
}
}
