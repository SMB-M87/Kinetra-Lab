#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/picking.h"
#include "evo/presentation/brain_in_place.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr Vec2 picture{1920, 1080};
constexpr float panels_out_of_sight = 5;
constexpr std::uint64_t ticks_a_step_before = 100;

evo::World land() {
    return {evo::regions_settings(evo::Region::meadow), Land::seed,
            evo::graduate_founders(evo::stored_schools())};
}
}

Land::Land(double lead_seconds, float larger)
    : memory_(std::make_shared<kinetra_lab::GuideMemory>()), larger_(larger) {
    session_ = evo::create_session(land(), memory_);
    session_->run_every_due_tick();
    memory_->chosen_view->mode = view.mode;
    application().set_view(evo::View::lab);
    application().layers.senses = application().layers.goals = false;
    application().clear_selection();
    application().ups = ticks_a_step_before * Stage::steps_per_second;
    while (world().seconds() < lead_seconds)
        step();
    application().ups = evo::Application::real_time_ups;
    application().clear_selection();
}

void Land::step(double speed) {
    kinetra::Camera2D seen;
    seen.viewport = picture;
    if (seen_)
        seen = camera(*seen_);
    session_->advance(Stage::step_seconds * speed, input_.next_frame(), seen);
}

void Land::look(const WorldStaging &staging, float larger) {
    seen_ = staging;
    larger_ = larger;
}

void Land::point_at(Vec2 place) {
    input_.move_to((place + picture * (panels_out_of_sight - 1) / 2) / larger_);
}

Vec2 Land::shown(Vec2 in_the_game, float larger) {
    return in_the_game * larger - picture * (panels_out_of_sight - 1) / 2;
}

std::optional<Vec2> Land::on_hand(std::string_view card) const {
    const auto &entries = session_->explained().entries();
    const auto found = std::ranges::find(entries, card, &kinetra::ui::ExplainEntry::card);
    if (found == entries.end())
        return std::nullopt;
    const auto &row = found->rect;
    return shown({row.center().x, row.top() + row.size.y / 4}, larger_);
}

std::optional<Vec2> Land::seen_at(Vec2 place, float height) const {
    const kinetra::SceneCamera eye{camera(*seen_), seen_->view};
    const auto seen = eye.screen(kinetra::at_height(place, height));
    return seen ? std::optional(shown(*seen, larger_)) : std::nullopt;
}

std::optional<Vec2> Land::brain_input(std::size_t sense) const {
    const auto brain =
        evo::brain_in_place(session_->application(), kinetra::SceneCamera{camera(*seen_), seen_->view});
    if (!brain || brain->place.share < 1)
        return std::nullopt;
    return shown(brain->graph.inputs.at(sense), larger_);
}

void Land::dive_into(std::uint32_t creature) {
    creature_ = creature;
    application().follow(creature_);
    application().close_panel();
}

const evo::Creature &Land::creature() const {
    const auto found = std::ranges::find(world().creatures(), creature_, &evo::Creature::id);
    if (found == world().creatures().end())
        throw std::logic_error("The film's creature to dive into is not there");
    return *found;
}

std::optional<Vec2> Land::caller_shown_at() const {
    const auto heard = creature().heard_from;
    const auto found = std::ranges::find_if(world().creatures(),
                                            [&](const evo::Creature &other) { return other.id == heard; });
    if (found == world().creatures().end())
        return std::nullopt;
    return session_->application().drawn(*found).position;
}

kinetra::Camera2D Land::camera(const WorldStaging &staging) const {
    return {.position = staging.middle,
            .pixels_per_unit = picture.y / staging.world_high / larger_,
            .viewport = picture * panels_out_of_sight / larger_};
}

WorldStaging Land::on_the_way_in(const WorldStaging &from, float share, float how_deep,
                                 std::optional<Vec2> towards) const {
    const auto &chosen = creature();
    const Vec2 place = towards.value_or(session_->application().drawn(chosen).position);
    const float brain = evo::creature_rise(chosen, world().settings()).body.top();
    const kinetra::SceneCamera eye{camera({from.view, place, from.world_high}), from.view};
    const Vec2 middle = eye.camera().viewport / 2, over_the_brain = eye.ground(middle, brain);
    const float high_at_the_brain =
        picture.y / larger_ / eye.pixels_per_unit(kinetra::at_height(over_the_brain, brain));
    const float deeper = kinetra::exp(-how_deep * share);
    return {from.view, place + (place - over_the_brain) + (from.middle - place) * (deeper * (1 - share)),
            from.world_high * deeper + (from.world_high - high_at_the_brain)};
}

Land Dive::begun() {
    Land land(lead_seconds, larger);
    for (int tick = 0; tick < ticks_more; ++tick)
        land.step();
    land.dive_into(creature);
    return land;
}

void Land::draw(kinetra::Runtime &runtime, const WorldStaging &staging) {
    auto seen = camera(staging);
    const Vec2 shown = runtime.camera.viewport;
    memory_->accessibility->calm = true;
    runtime.begin();
    runtime.draw_into({shown * (1 - panels_out_of_sight) / 2, shown * panels_out_of_sight}, seen,
                      [&] { session_->render(runtime); });
    runtime.end();
    memory_->accessibility->calm = false;
}
}
