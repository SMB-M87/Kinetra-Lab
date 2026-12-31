#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "evo/configuration.h"
#include "evo/graduates.h"

#include <kinetra/runtime/engine.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr std::uint32_t night_seed = 54;
constexpr Vec2 picture{1920, 1080};
constexpr float larger = 1.8f;
constexpr float around_the_picture = 2;

evo::World family() {
    return {evo::regions_settings(evo::Region::meadow), night_seed,
            evo::graduate_founders(evo::stored_schools())};
}

Vec2 in_the_game(Vec2 place) {
    return (place + picture * (around_the_picture - 1) / 2) / larger;
}

Vec2 in_the_picture(Vec2 place) {
    return place * larger - picture * (around_the_picture - 1) / 2;
}
}

Night::Night() : memory_(std::make_shared<kinetra_lab::GuideMemory>()) {
    auto world = family();
    while (world.seconds() < lead_seconds)
        world.tick();
    session_ = evo::create_session(std::move(world), memory_);
    session_->run_every_due_tick();
    memory_->chosen_view->mode = round_the_fire.view.mode;
    auto &application = session_->application();
    application.set_view(evo::View::lab);
    application.layers.senses = application.layers.goals = false;
    for (int tick = 0; tick < Stage::steps_per_second; ++tick)
        step();
}

kinetra::Camera2D Night::camera() const {
    kinetra::Camera2D camera;
    camera.viewport = picture * around_the_picture / larger;
    camera.position = round_the_fire.middle;
    camera.pixels_per_unit = picture.y / round_the_fire.world_high / larger;
    return camera;
}

void Night::step() {
    auto seen = camera();
    session_->application().clear_selection();
    session_->advance(Stage::step_seconds, input_.next_frame(), seen);
}

void Night::point_at(Vec2 place) {
    input_.move_to(in_the_game(place));
}

void Night::open_hand() {
    input_.click(kinetra::MouseButton::right);
}

void Night::withdraw_hand() {
    input_.click();
}

Vec2 Night::creature() const {
    const auto found =
        std::ranges::find(world().creatures(), std::uint32_t{beside_the_fire}, &evo::Creature::id);
    if (found == world().creatures().end())
        throw std::logic_error("The film's creature beside the fire is not there");
    const auto place = session_->application().drawn(*found).position;
    return in_the_picture(kinetra::SceneCamera{camera(), round_the_fire.view}
                              .screen(kinetra::at_height(place, world().settings().creature_radius))
                              .value());
}

std::optional<Vec2> Night::on_hand(std::string_view card) const {
    const auto &shown = session_->explained().entries();
    const auto found = std::ranges::find(shown, card, &kinetra::ui::ExplainEntry::card);
    if (found == shown.end())
        return std::nullopt;
    const auto &row = found->rect;
    return in_the_picture({row.center().x, row.top() + row.size.y / 4});
}

void Night::draw(kinetra::Runtime &runtime) {
    const auto window = runtime.camera.viewport;
    auto seen = camera();
    runtime.begin();
    runtime.draw_into({window * (1 - around_the_picture) / 2, window * around_the_picture}, seen,
                      [&] { session_->render(runtime); });
    runtime.end();
}
}
