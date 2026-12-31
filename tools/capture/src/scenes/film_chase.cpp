#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "dotio/navigation/grid.h"
#include "dotio/navigation/route.h"
#include "dotio/picking.h"
#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/effects.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr std::uint32_t chase_seed = 36;
constexpr float near_a_corner = 80, near_a_turn = 30;
const std::array<dotio::math::GridEntry, 4> round_the_green{{{83, 101}, {84, 111}, {93, 111}, {92, 101}}};
constexpr kinetra::Color aim_color{1, 0.8f, 0.16f}, flown_color{1, 0.8f, 0.16f, 0.4f};
constexpr float aim_pixels = 8, ring_pixels = 11, arrow_pixels = 15;

Vec2 way_to(dotio::Simulation &world, Vec2 goal) {
    const Vec2 here = world.get_player().body.position;
    const auto route = dotio::plan_route(world.grid(), here, goal);
    if (route.empty())
        return {};
    const bool turning = route.size() > 1 && kinetra::distance(route.front(), here) < near_a_turn;
    return kinetra::normalized(route[turning ? 1 : 0] - here);
}

Chase::Aim aim_of(const dotio::Arrow &arrow, std::size_t slot, const dotio::Player &player, Vec2 offset,
                  double now) {
    const Vec2 apart = arrow.body.position - player.body.position;
    const Vec2 closing = arrow.body.velocity - player.body.velocity;
    const float ticks = -kinetra::dot(apart, closing) / kinetra::dot(closing, closing);
    const Vec2 from = arrow.body.position + offset;
    return {from, from + arrow.body.velocity * ticks, now, now + double(ticks), slot};
}

Vec2 place_of_arrow(dotio::Simulation &world, std::size_t slot) {
    for (const auto &arrow : world.get_arrows())
        if (slot-- == 0)
            return arrow.body.position;
    throw std::out_of_range("The film's arrow has no slot");
}
}

Chase::Chase(double lead) : application_(chase_seed, dotio::Difficulty::hard), feedback_(chase_seed) {
    application_.debug = true;
    application_.invulnerable = true;
    camera_.viewport = {1920, 1080};
    camera_.pixels_per_unit = dotio::initial_zoom;
    for (int step = 0; step < static_cast<int>(lead * Stage::steps_per_second); ++step)
        this->step();
}

double Chase::speed(int picture) {
    const float slowed =
        kinetra::smoothstep(static_cast<float>(picture - shot_in) / static_cast<float>(slowed_in - shot_in));
    return kinetra::lerp(1.f, static_cast<float>(slowest), slowed);
}

WorldStaging Chase::seen_in(int picture) {
    const float share = static_cast<float>(picture) / static_cast<float>(pictures - 1);
    return {round_the_player.view, round_the_player.middle,
            kinetra::lerp(round_the_player.world_high, nearer, share)};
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
    feedback_.advance(Stage::step_seconds, world, {});
    follow_arrows(flying);
}

void Chase::follow_arrows(const std::vector<bool> &flying) {
    auto &world = application_.simulation();
    const double now = double(application_.ticks_total());
    std::erase_if(aims_, [&](const Aim &aim) { return aim.arrives < now; });
    std::size_t slot = 0;
    for (const auto &arrow : world.get_arrows()) {
        if (watched_ && watched_->arrow == slot)
            watched_flies_ = watched_flies_ && arrow.is_active;
        if (arrow.is_active && !flying.at(slot)) {
            aims_.push_back(aim_of(arrow, slot, world.get_player(), world.world_offset(), now));
            if (now == watched_shot) {
                watched_ = aims_.back();
                watched_flies_ = true;
            }
        }
        ++slot;
    }
}

void Chase::draw_watched(kinetra::Runtime &runtime, const kinetra::SceneCamera &eye) {
    ring_.reset();
    if (!watched_)
        return;
    auto &world = application_.simulation();
    const float radius = dotio::world_length(world.get_player().body.radius);
    const Vec2 at = dotio::to_world(watched_->at - world.world_offset());
    const auto scene = runtime.scene(eye.view());
    const auto where_arrows_fly = runtime.raised(dotio::solid_height::enemy / 2);
    if (watched_flies_) {
        const Vec2 here = dotio::to_world(place_of_arrow(world, watched_->arrow));
        const Vec2 from = dotio::to_world(watched_->from - world.world_offset());
        runtime.renderer().line(from, here, runtime.camera.world_length(aim_pixels / 2), flown_color);
        const Vec2 edge = at - kinetra::normalized(at - here) * radius;
        runtime.renderer().line(here, edge, runtime.camera.world_length(aim_pixels), aim_color);
        runtime.renderer().circle(here, runtime.camera.world_length(arrow_pixels), aim_color);
    }
    runtime.renderer().ellipse_outline(at, {radius, radius}, 0, runtime.camera.world_length(ring_pixels),
                                       aim_color);
    ring_ = eye.screen(kinetra::at_height(at, dotio::solid_height::enemy / 2));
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
    draw_watched(runtime, eye);
    auto hurt = dotio::feedback_color::hurt;
    hurt.a = kinetra::feedback_playful.flash_opacity;
    kinetra::draw_flash(runtime, feedback_.flash(), hurt, {{0, 0}, runtime.camera.viewport});
    runtime.end();
    return eye.screen(kinetra::at_height(dotio::to_world(player.position), 0)).value();
}
}
