#include "evo/hand_menu.h"
#include "evo/births_deaths.h"

#include <kinetra/view/ui/placement.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <limits>
#include <tuple>
#include <utility>

namespace evo {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;
using ui::Rect;

constexpr float pad = 7, title_height = 16, line_gap = 3, sentence_height = 28, room_gap = 6, off_place = 1;

float overlap(const Rect &one, const Rect &other) {
    const float wide = std::min(one.right(), other.right()) - std::max(one.left(), other.left());
    const float high = std::min(one.bottom(), other.bottom()) - std::max(one.top(), other.top());
    return std::max(0.f, wide) * std::max(0.f, high);
}
}

namespace {
bool drawn_at(const Application &application, const kinetra::SceneCamera &eye, Vec2 pixel, std::uint32_t id) {
    const auto on_drawn_body = [&] {
        const auto &creature = *creature_with(application.world().creatures(), id);
        return on_body(application, eye, pixel, creature) || on_belongings(application, eye, pixel, creature);
    };
    return dot_at(application, eye, pixel) == id || (bodies_shown(application, eye) && on_drawn_body());
}
}

HandThing thing_at(const Application &application, TerrainLook &look, const kinetra::SceneCamera &eye,
                   Vec2 pixel, std::optional<std::uint32_t> named) {
    const auto world = application.worlds_begun();
    const auto in_window = [&](std::optional<std::uint32_t> id) {
        return id && spot_in_window(application, eye, *id) ? id : std::nullopt;
    };
    const auto of_creature = [&](std::uint32_t id) { return HandThing{HandTarget::creature, {}, id, world}; };
    const auto creature = in_window(
        creatures_shown(application, eye) ? creature_at(application, look, eye, pixel) : std::nullopt);
    if (creature && drawn_at(application, eye, pixel, *creature))
        return of_creature(*creature);
    if (const auto bearer = in_window(named))
        return of_creature(*bearer);
    if (const auto *camp = camp_at(application, eye, pixel))
        return {HandTarget::camp, camp->center, {}, world};
    if (creature)
        return of_creature(*creature);
    return {HandTarget::ground, eye.ground(pixel), {}, world};
}

bool on_creature(const Application &application, TerrainLook &look, const kinetra::SceneCamera &eye,
                 Vec2 pixel, std::uint32_t id, float reach) {
    const auto *creature = creature_with(application.world().creatures(), id);
    if (!creature || !creatures_shown(application, eye))
        return false;
    const auto center = eye.screen(dot_place(application, *creature));
    return (center && kinetra::distance(*center, pixel) <= reach) ||
           (creature_at(application, look, eye, pixel) == id && drawn_at(application, eye, pixel, id));
}

std::optional<Vec2> place_of(const Application &application, const HandThing &thing) {
    if (thing.world != application.worlds_begun())
        return std::nullopt;
    const auto &world = application.world();
    if (thing.target == HandTarget::creature) {
        const auto found = std::ranges::find(world.creatures(), thing.creature, &Creature::id);
        return found == world.creatures().end() ? std::nullopt
                                                : std::optional{application.drawn(*found).position};
    }
    if (thing.target == HandTarget::camp &&
        std::ranges::find(world.camps(), thing.place, &Camp::center) == world.camps().end())
        return std::nullopt;
    return thing.place;
}

float HandMenuSize::height() const {
    const auto many = static_cast<float>(lines);
    return (2 * pad + title_height + many * line_gap + sentence_height) * scale + many * line;
}

HandMenuLayout hand_menu_layout(Vec2 corner, const HandMenuSize &size) {
    const float scale = size.scale, inside = size.width - 2 * pad * scale;
    HandMenuLayout layout;
    layout.bounds = {corner, {size.width, size.height()}};
    Vec2 at = corner + Vec2{pad, pad} * scale;
    layout.title = {at, {inside, title_height * scale}};
    at.y += title_height * scale;
    for (std::size_t index = 0; index < size.lines; ++index) {
        layout.lines.push_back({at, {inside, size.line}});
        at.y += size.line + line_gap * scale;
    }
    layout.sentence = {at, {inside, sentence_height * scale}};
    return layout;
}

bool HandMenuRoom::free(Rect box) const {
    return box.left() >= area.left() && box.top() >= area.top() && box.right() <= area.right() &&
           box.bottom() <= area.bottom() &&
           std::ranges::all_of(taken, [&](const Rect &other) { return overlap(box, other) <= 0; });
}

Vec2 hand_menu_corner(Vec2 size, Vec2 anchor, float clear, const HandMenuRoom &room) {
    const std::array beside{Vec2{anchor.x + clear, anchor.y - size.y / 2},
                            Vec2{anchor.x - clear - size.x, anchor.y - size.y / 2},
                            Vec2{anchor.x - size.x / 2, anchor.y + clear},
                            Vec2{anchor.x - size.x / 2, anchor.y - clear - size.y}};
    std::vector<float> across{anchor.x + off_place, anchor.x - off_place - size.x};
    std::vector<float> down{anchor.y + off_place, anchor.y - off_place - size.y};
    for (const auto corner : beside) {
        across.push_back(corner.x);
        down.push_back(corner.y);
    }
    for (const auto &other : room.taken) {
        across.insert(across.end(), {other.right() + room_gap, other.left() - room_gap - size.x});
        down.insert(down.end(), {other.bottom() + room_gap, other.top() - room_gap - size.y});
    }
    const Rect around{anchor - Vec2{clear, clear}, Vec2{clear, clear} * 2};
    constexpr float over_reach = 1e4f, second_choice = 8;
    std::optional<std::tuple<bool, bool, int, float, float>> least;
    Vec2 best;
    for (const float x : across)
        for (const float y : down) {
            const auto box = ui::kept_inside({{x, y}, size}, room.area);
            float cost = std::numeric_limits<float>::max();
            for (std::size_t side = 0; side < beside.size(); ++side)
                cost = std::min(cost, kinetra::distance(box.corner, beside[side]) +
                                          second_choice * static_cast<float>(side));
            int panels = 0;
            float covered = 0;
            for (const auto &other : room.taken)
                if (const float shared = overlap(box, other); shared > 0) {
                    ++panels;
                    covered += shared;
                }
            const bool over_place = box.contains(anchor);
            if (!over_place && overlap(box, around) > 0)
                cost += over_reach - ui::distance_to(box, anchor);
            const std::tuple here{panels > 0, over_place, panels, covered, cost};
            if (!least || here < *least) {
                least = here;
                best = box.corner;
            }
        }
    return best;
}

HandMenu::HandMenu(const Application &application, const HandThing &thing, Vec2 clicked)
    : thing_(thing), clicked_(clicked) {
    offer(application.lab());
}

void HandMenu::offer(bool lab) {
    tools_ = tools_for(thing_.target, lab);
    if (std::ranges::find(tools_, lit_) == tools_.end())
        lit_ = tools_.front();
    if (std::ranges::find(tools_, HandTool::move) == tools_.end())
        lift(false);
}

void HandMenu::lift(bool up) {
    lifted_ = up;
    aim_.reset();
}

void HandMenu::aim(std::optional<Vec2> place) {
    aim_ = place && kinetra::finite(*place) ? place : std::nullopt;
}

void HandMenu::place(const HandMenuSize &size, Vec2 anchor, float clear, HandMenuRoom room) {
    const Vec2 wanted{size.width, size.height()};
    const bool stands = corner_ && wanted == Vec2{size_.width, size_.height()} &&
                        (room == room_ || room.free({*corner_, wanted}));
    size_ = size;
    anchor_ = anchor;
    room_ = std::move(room);
    if (!stands)
        corner_ = hand_menu_corner(wanted, anchor, clear, room_);
}

std::optional<HandMenuLayout> HandMenu::layout() const {
    return corner_ ? std::optional{hand_menu_layout(*corner_, size_)} : std::nullopt;
}

HandSentence hand_sentence(const Application &application, HandTool tool, Vec2 place,
                           std::optional<std::uint32_t> creature) {
    auto why = application.touch_refusal(tool, place, creature);
    if (!why.empty())
        return {false, std::move(why)};
    return {true, application.hand_preview(tool, place, creature).hint};
}

HandSentence hand_sentence(const Application &application, const HandMenu &menu, HandTool tool) {
    const auto place = place_of(application, menu.thing());
    if (!place)
        return {};
    if (tool != HandTool::move)
        return hand_sentence(application, tool, *place);
    if (!menu.lifted())
        return {true, "Takes it up: then click where it goes."};
    if (!menu.aim())
        return {true, "Click where it goes, or itself to leave it."};
    return hand_sentence(application, tool, *menu.aim(), menu.thing().creature);
}

}
