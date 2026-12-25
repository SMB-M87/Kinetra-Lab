#include "skatepark/presentation/build_mode.h"

#include "skatepark/look.h"
#include "skatepark/offers.h"

#include <kinetra/runtime/settings_view.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;
using kinetra::Vec3;

constexpr float beside_the_park = 12, ahead_of_the_board = 3;
constexpr double first_wait = 0.28, next_wait = 0.07;
constexpr double reading_time = 2.5;
constexpr float follow_the_wheel = 0.25f, hand_shakes = 4;
constexpr double settling_time = 0.1;
constexpr std::size_t move_tool = 0;

bool is_floor(const Part &part) {
    return part.kind == PartKind::ground || part.kind == PartKind::terrain;
}

std::string named(const Part &part) {
    return std::string(name(part.kind));
}

bool same(Vec2 now, const std::optional<Vec2> &then) {
    return then && kinetra::distance(now, *then) <= hand_shakes;
}

int way(float direction) {
    return direction > 0.5f ? 1 : direction < -0.5f ? -1 : 0;
}

float height_at(const ParkScene &place, Vec2 at) {
    constexpr float above = 100;
    const auto hit = place.scene.cast({kinetra::at_height(at, above), {0, 0, -1}}, 2 * above);
    return hit ? hit->point().z : 0;
}

}

void BuiltPark::change(const Park &after) {
    const auto change = park_change(park, after);
    change_scene(place, after, change);
    model.change(after, change);
    park = after;
}

bool BuildMode::enter(const BuiltPark &built, const RiderState &ride, const kinetra::EyeView &from,
                      kinetra::Device device, bool calm) {
    if (!builder_) {
        if (!park_problems(built.park).empty())
            return false;
        builder_.emplace(built.park);
    }
    const auto pose = ride.board.pose();
    const Vec3 ahead = kinetra::rotated({ride.travel, 0, 0}, pose.rotation);
    const Vec2 board{pose.position.x, pose.position.y};
    open_ = true;
    held_.reset();
    focus_.reset();
    actions_ = {.device = device};
    note_ = {};
    resting_ = false;
    aimed_.reset();
    rests_at_.reset();
    mark(on_grid(board + Vec2{ahead.x, ahead.y} * ahead_of_the_board), built.park);
    settle();
    start_ = nearest_start(built.park, built.place, wanted_start_);
    camera_.enter(built.place.scene, from, marker_, calm);
    measure(built);
    find_pointed(built);
    ask(built);
    return true;
}

BarPress BuildMode::frame(ui::Frame &frame, Vec2 viewport, ScreenWords &words) {
    const bool touch = actions_.device == kinetra::Device::touch;
    layout_ = bar_layout(frame.theme(), tools_, viewport, touch, first_);
    strip_ = build_strip_frame(frame, viewport, layout_, told(), words);
    return bar_frame(
        frame, tools_, layout_,
        {.chosen = tool_, .focus = focus_, .can_undo = can_undo_, .can_remove = removable_.has_value()},
        words);
}

void BuildMode::hold(const kinetra::Input &input) {
    actions_ = kinetra::read_actions(input, build_bindings(), actions_);
}

BuildStep BuildMode::advance(const kinetra::Input &input, const BarPress &pressed, double elapsed,
                             Vec2 viewport, BuiltPark built) {
    BuildStep done;
    const auto before = actions_;
    actions_ = kinetra::read_actions(input, build_bindings(), before);
    if (note_.passed)
        note_.left -= elapsed;
    if (note_.left <= 0)
        note_ = {};
    point(input, before, elapsed, viewport, built);
    find_pointed(built);
    ask(built);
    if (pressed.scrolled)
        first_ = *pressed.scrolled;
    if (pressed.on)
        press(*pressed.on, built, done);
    const bool clicked = actions_.point.started && !pressed && !on_screen_controls(actions_.point.position);
    if (clicked && (actions_.device == kinetra::Device::mouse || (tool_ == move_tool && !held_)))
        put(built, done);
    if (actions_[BuildAction::bar].started) {
        focus_ = focus_ ? std::nullopt : std::optional{BarPlace{false, tool_}};
        first_ = first_with(layout_, tool_);
        bar_by_tab_ = input.down(kinetra::Key::tab) || input.hit(kinetra::Key::tab);
    }
    for (const auto action :
         {BuildAction::place, BuildAction::turn, BuildAction::remove, BuildAction::undo, BuildAction::view,
          BuildAction::zoom, BuildAction::parks, BuildAction::ride, BuildAction::previous, BuildAction::next})
        if (actions_[action].started) {
            if (action == BuildAction::place && focus_)
                press(BarPlace{*focus_}, built, done);
            else
                act(action, built, done);
        }
    find_pointed(built);
    ask(built);
    camera_.advance(built.place.scene, elapsed, viewport);
    if (done.ride)
        open_ = false;
    return done;
}

bool BuildMode::on_screen_controls(Vec2 pixel) const {
    return layout_.area.contains(pixel) || strip_.contains(pixel) ||
           pixel.y < kinetra::SettingsOverlay::toolbar_height;
}

Vec2 BuildMode::held_place(const Park &park) const {
    const Vec2 stood = park[*held_].place;
    return stood + on_grid(marker_ - grip_ - stood);
}

void BuildMode::point(const kinetra::Input &input, const BuildActions &before, double elapsed, Vec2 viewport,
                      const BuiltPark &built) {
    camera_.zoom(actions_.zoom);
    if (actions_.device == kinetra::Device::mouse) {
        point_with_mouse(before, elapsed, viewport, built);
        return;
    }
    rests_at_ = actions_.mouse;
    if (actions_.device == kinetra::Device::touch) {
        const bool alone = input.fingers.size() == 1;
        if (alone && actions_.panning && !on_screen_controls(input.fingers.front().start)) {
            const Vec2 now = input.fingers.front().position;
            if (const auto by =
                    camera_.dragged(now - actions_.pan, now, height_at(built.place, marker_), viewport)) {
                aimed_.reset();
                mark(marker_ + *by, built.park);
            }
        } else if (actions_.point.started && !on_screen_controls(actions_.point.position)) {
            point_at(actions_.point.position, viewport, built);
        }
        camera_.look_at(marker_);
        settle();
        return;
    }
    if (focus_)
        move_focus(before);
    else if (step(elapsed, before)) {
        aimed_.reset();
        mark(marker_, built.park);
        camera_.look_at(marker_);
    }
    settle();
}

void BuildMode::point_with_mouse(const BuildActions &before, double elapsed, Vec2 viewport,
                                 const BuiltPark &built) {
    const Vec2 mouse = actions_.mouse;
    if (actions_.zoom != 0 || actions_.panning)
        rests_at_.reset();
    if (actions_.panning && before.panning) {
        const auto by = camera_.dragged(mouse - actions_.pan, mouse,
                                        height_at(built.place, camera_.looks_at()), viewport);
        if (by)
            camera_.look_at(camera_.looks_at() - *by);
    } else if (on_screen_controls(mouse)) {
        marker_ = settled_.marker;
        aimed_ = settled_.solid;
    } else if (!same(mouse, rests_at_)) {
        rests_at_.reset();
        point_at(mouse, viewport, built);
        still_ = same(mouse, still_at_) ? still_ + elapsed : 0;
        if (still_ == 0)
            still_at_ = mouse;
        const bool rests = still_ >= settling_time && kinetra::distance(mouse, before.mouse) == 0;
        if (rests || actions_.point.started)
            settle();
    }
    if (actions_.zoom > 0)
        camera_.look_at(kinetra::lerp(camera_.looks_at(), marker_, follow_the_wheel));
}

void BuildMode::settle() {
    settled_ = {marker_, aimed_};
}

void BuildMode::point_at(Vec2 pixel, Vec2 viewport, const BuiltPark &built) {
    const auto seen = camera_.eye(viewport);
    const auto hit = built.place.scene.cast(seen.ray(pixel), seen.range().farthest);
    if (!hit)
        return;
    aimed_ = hit->solid;
    mark({hit->point().x, hit->point().y}, built.park);
}

void BuildMode::mark(Vec2 at, const Park &park) {
    const auto around = park_extent(park);
    marker_ = {std::clamp(at.x, around.min.x - beside_the_park, around.max.x + beside_the_park),
               std::clamp(at.y, around.min.y - beside_the_park, around.max.y + beside_the_park)};
}

bool BuildMode::step(double elapsed, const BuildActions &before) {
    const Vec2 toward = actions_.move;
    if (way(toward.x) == 0 && way(toward.y) == 0)
        return false;
    const auto once = [&] { marker_ = on_grid(marker_) + camera_.on_floor(toward) * placing_grid; };
    if (way(before.move.x) != way(toward.x) || way(before.move.y) != way(toward.y)) {
        once();
        wait_ = first_wait;
        return true;
    }
    bool moved = false;
    for (wait_ -= elapsed; wait_ <= 0; wait_ += next_wait) {
        once();
        moved = true;
    }
    return moved;
}

void BuildMode::move_focus(const BuildActions &before) {
    const int across = way(actions_.move.x) == way(before.move.x) ? 0 : way(actions_.move.x);
    const int along = way(actions_.move.y) == way(before.move.y) ? 0 : way(actions_.move.y);
    if (along != 0)
        focus_ = focus_->on_actions ? BarPlace{false, tool_} : BarPlace{true, 0};
    const auto count = focus_->on_actions ? bar_actions.size() : tools_.size();
    if (across != 0)
        focus_->index = (focus_->index + (across > 0 ? 1 : count - 1)) % count;
    if (!focus_->on_actions)
        first_ = first_with(layout_, focus_->index);
}

void BuildMode::find_pointed(const BuiltPark &built) {
    const auto under = aimed_ && built.place.scene.contains(*aimed_) ? part_of(built.place, *aimed_)
                                                                     : part_under(built.place, marker_);
    pointed_ = under && built.park[*under].kind != PartKind::terrain ? under : std::nullopt;
    removable_ = removable(built);
    holding_ = holding(built.park);
}

std::optional<std::size_t> BuildMode::removable(const BuiltPark &built) const {
    if (tool_ == move_tool)
        return held_ ? held_ : pointed_;
    if (attempt_ && attempt_->in_the_way && *attempt_->in_the_way < built.park.size() &&
        !is_floor(built.park[*attempt_->in_the_way]))
        return attempt_->in_the_way;
    return pointed_ && !is_floor(built.park[*pointed_]) ? pointed_ : std::nullopt;
}

void BuildMode::press(const BarPlace &on, BuiltPark &built, BuildStep &done) {
    if (on.on_actions) {
        act(bar_actions.at(on.index), built, done);
        return;
    }
    choose(on.index);
    focus_.reset();
}

void BuildMode::choose(std::size_t tool) {
    tool_ = tool;
    first_ = first_with(layout_, tool);
    held_.reset();
    note_ = {};
    resting_ = false;
}

void BuildMode::act(BuildAction action, BuiltPark &built, BuildStep &done) {
    switch (action) {
    case BuildAction::place:
        put(built, done);
        break;
    case BuildAction::turn:
        turn(built, done);
        break;
    case BuildAction::remove:
        remove(built, done);
        break;
    case BuildAction::undo:
        if (builder_->undo())
            changed(built, done, "Undone.");
        else
            tell("Nothing to undo.");
        break;
    case BuildAction::view:
        camera_.turn_on();
        camera_.look_at(marker_);
        break;
    case BuildAction::zoom:
        camera_.next_distance();
        camera_.look_at(marker_);
        break;
    case BuildAction::parks:
        done.parks = true;
        break;
    case BuildAction::ride:
        done.ride = true;
        break;
    case BuildAction::previous:
        choose((tool_ + tools_.size() - 1) % tools_.size());
        break;
    case BuildAction::next:
        choose((tool_ + 1) % tools_.size());
        break;
    case BuildAction::bar:
    case BuildAction::count:
        break;
    }
}

void BuildMode::put(BuiltPark &built, BuildStep &done) {
    if (tool_ == move_tool && !held_) {
        if (!pointed_)
            return;
        held_ = pointed_;
        held_turn_ = 0;
        grip_ = marker_ - built.park[*held_].place;
        note_ = {};
        resting_ = false;
        return;
    }
    ask(built);
    if (!attempt_ || !attempt_->allowed())
        return;
    if (held_) {
        const auto what = named(built.park[*held_]);
        builder_->move(*held_, held_place(built.park), held_turn_);
        changed(built, done, "Put down the " + what + '.');
    } else {
        builder_->place(attempt_->parts.front());
        changed(built, done, "Placed the " + named(attempt_->parts.front()) + '.');
        resting_ = true;
    }
}

void BuildMode::turn(BuiltPark &built, BuildStep &done) {
    if (tool_ != move_tool) {
        turn_ = (turn_ + placing_turn) % turns;
        return;
    }
    if (held_) {
        held_turn_ = (held_turn_ + 1) % (turns / placing_turn);
        return;
    }
    if (!pointed_)
        return;
    const auto part = *pointed_;
    const auto what = named(built.park[part]);
    if (const auto turned = builder_->turn(part); turned.allowed()) {
        changed(built, done, "Turned the " + what + '.');
        aimed_ = built.place.parts[part].front();
        settle();
    } else
        tell("Cannot turn: " + turned.refusal + '.', true);
}

void BuildMode::remove(BuiltPark &built, BuildStep &done) {
    if (!removable_)
        return;
    const auto what = named(built.park[*removable_]);
    const auto gone = builder_->remove(*removable_);
    changed(built, done,
            "Removed the " + what +
                (gone > 1 ? " and what stood on it: " + std::to_string(gone) + " parts" : "") +
                ". UNDO brings it back.");
}

void BuildMode::changed(BuiltPark &built, BuildStep &done, std::string note) {
    built.change(builder_->park());
    done.changed = true;
    ++changes_;
    held_.reset();
    aimed_.reset();
    attempt_.reset();
    resting_ = false;
    const auto start = nearest_start(built.park, built.place, wanted_start_);
    if (start.place.x != start_.place.x || start.place.y != start_.place.y)
        note += start.place.x == wanted_start_.place.x && start.place.y == wanted_start_.place.y
                    ? " The start is back in its place."
                    : " The start moved to the nearest level place.";
    start_ = start;
    tell(std::move(note));
    rests_at_ = actions_.mouse;
    mark(marker_, built.park);
    settle();
    measure(built);
    find_pointed(built);
    ask(built);
}

void BuildMode::measure(const BuiltPark &built) {
    parts_ = built.park.size();
    drawn_ = built.model.triangles();
    full_ = std::max(static_cast<float>(parts_) / static_cast<float>(most_parts),
                     static_cast<float>(drawn_) / static_cast<float>(most_park_triangles));
    can_undo_ = builder_->can_undo();
}

std::size_t BuildMode::triangles_in(Part part) {
    part.place = {};
    part.turn = 0;
    const auto known = std::ranges::find(counted_, part, &Counted::part);
    if (known != counted_.end())
        return known->triangles;
    const auto triangles = triangles_of(part);
    counted_.push_back({std::move(part), triangles});
    return triangles;
}

std::size_t BuildMode::triangles_after(const Attempt &attempt) {
    const auto &park = builder_->park();
    std::size_t after = drawn_;
    for (const auto &part : attempt.parts)
        after += triangles_in(part);
    for (const auto at : attempt.at)
        if (at < park.size())
            after -= triangles_in(park[at]);
    return after;
}

void BuildMode::ask(const BuiltPark &built) {
    const Asked now{tool_, held_ ? held_place(built.park) : on_grid(marker_), held_ ? held_turn_ : turn_,
                    held_, changes_};
    if (tool_ == move_tool && !held_) {
        attempt_.reset();
        if (now.change == asked_.change && !(now == asked_))
            pass();
        asked_ = now;
        return;
    }
    if (attempt_ && now == asked_)
        return;
    if (now.change == asked_.change && !(now == asked_)) {
        pass();
        resting_ = false;
    }
    asked_ = now;
    if (held_) {
        attempt_ = builder_->try_move(*held_, held_place(built.park), held_turn_);
    } else {
        auto part = parts_on_offer()[tool_ - 1];
        part.place = marker_;
        part.turn = turn_;
        attempt_ = builder_->try_place(part);
    }
    if (attempt_->allowed() && triangles_after(*attempt_) > most_park_triangles)
        attempt_->refusal = "the park is full: remove a part first";
    removable_ = removable(built);
    holding_ = holding(built.park);
}

void BuildMode::tell(std::string what, bool refused) {
    note_ = {.text = std::move(what), .left = reading_time, .refused = refused};
}

void BuildMode::pass() {
    if (note_.refused)
        note_ = {};
    note_.passed = true;
}

std::string BuildMode::holding(const Park &park) const {
    if (tool_ != move_tool)
        return "Place a " + named(parts_on_offer()[tool_ - 1]);
    if (held_)
        return "Moving the " + named(park[*held_]);
    return pointed_ ? "Pick up the " + named(park[*pointed_]) : "Pick up a part";
}

BuildTold BuildMode::told() const {
    BuildTold told{.holding = holding_, .parts = parts_, .full = full_};
    const bool refused = attempt_ && !attempt_->allowed();
    if (!note_.text.empty() && !(note_.passed && refused)) {
        told.message = note_.text;
        told.refused = note_.refused;
    } else if (refused) {
        told.message = "Not here: " + attempt_->refusal + '.';
        told.refused = true;
    } else if (actions_.device == kinetra::Device::touch) {
        told.message =
            tool_ == move_tool && !held_ ? "Tap a part to pick it up." : "Drag to move it, then PLACE.";
    } else if (focus_) {
        told.message = bar_by_tab_ ? "Left and right choose, SPACE presses, TAB goes back to the park."
                                   : "Left and right choose, A presses, B goes back to the park.";
    } else {
        told.message = tool_ == move_tool && !held_
                           ? "Click a part to pick it up, R turns, G removes."
                           : "Click or SPACE places, R turns, U undoes, Q and E change the part.";
    }
    return told;
}

void BuildMode::show(const ParkScene &place, std::vector<kinetra::LitPiece> &pieces) {
    flag_.show(standing_at(place.scene, start_), pieces);
    const auto &park = builder_->park();
    if (attempt_ && !resting_) {
        ghost_.show(attempt_->parts, attempt_->allowed() ? look::fits_here : look::refused_here, pieces);
        if (const auto other = attempt_->in_the_way; other && *other < park.size() && !is_floor(park[*other]))
            marked_.show({park[*other]}, look::in_the_way, pieces);
        return;
    }
    if (tool_ != move_tool)
        return;
    if (pointed_ && !is_floor(park[*pointed_])) {
        std::vector<Part> along;
        for (const auto each : builder_->together(*pointed_))
            along.push_back(park[each]);
        marked_.show(along, look::pointed_at, pieces);
        return;
    }
    const auto at = on_grid(marker_);
    mark_.show(kinetra::at_height(at, height_at(place, at)), look::pointed_at, pieces);
}

}
