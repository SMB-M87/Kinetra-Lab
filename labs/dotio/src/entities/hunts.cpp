#include "dotio/entities/hunts.h"

#include "dotio/entities/enemy.h"
#include "dotio/moments.h"
#include "dotio/navigation/grid.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/distance_field.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace dotio {
namespace {
bool within(kinetra::Vec2 offset, kinetra::Vec2 half) {
    return std::abs(offset.x) <= half.x && std::abs(offset.y) <= half.y;
}

bool may_enter(const HunterView &view, kinetra::Vec2 place) {
    const kinetra::Vec2 body{Enemy::hunter_radius, Enemy::hunter_radius};
    return !within(place - view.center, view.seen_half + body) &&
           within(place - view.center, view.active_half);
}

std::vector<kinetra::Vec2> entrances(const Simulation &world, const HunterView &view) {
    const auto &floor = world.grid().navigation();
    const kinetra::DistanceField walk(floor, view.center);
    std::vector<kinetra::Vec2> near, far;
    for (int cell = 0; cell < floor.width() * floor.height(); ++cell) {
        const auto place = floor.center(cell);
        if (!may_enter(view, place) || !walk.reachable(cell))
            continue;
        (within(place - view.center, view.near_half) ? near : far).push_back(place);
    }
    return near.empty() ? far : near;
}

std::optional<kinetra::Vec2> entrance_beside(const Simulation &world, const HunterView &view,
                                             kinetra::Vec2 place) {
    const auto places = entrances(world, view);
    const auto nearest = std::ranges::min_element(
        places, {}, [&](kinetra::Vec2 other) { return kinetra::length(other - place); });
    return nearest == places.end() ? std::nullopt : std::optional(*nearest);
}
}

void Hunts::keep_near(Simulation &world, const HunterView &view) const {
    auto &hunter = *world.hunter();
    if (!hunter.frozen && within(hunter.body.position - view.center, view.active_half))
        return;
    const auto place = entrance_beside(world, view, hunter.body.position);
    hunter.frozen = !place;
    hunter.route.stop();
    hunter.body.velocity = {};
    if (place)
        hunter.body.position = *place;
}

void Hunts::announce(Simulation &world, const HunterView &view) {
    const auto places = entrances(world, view);
    if (places.empty())
        return;
    const auto place =
        places[std::size_t(kinetra::uniform_index(world.hunter_random(), int(places.size())))];
    call_ = {world.absolute_cell(place), world.survival_seconds() + notice_seconds};
    world.add_moment({.kind = MomentKind::hunter_called, .at = place, .color = state_color::hunt});
}

void Hunts::send(Simulation &world, kinetra::Vec2 from) {
    auto &enemies = world.get_enemies();
    std::size_t chosen = 0;
    float farthest = -1;
    for (std::size_t slot = 0; slot < enemies.get_capacity(); ++slot) {
        if (!enemies[slot].is_active) {
            chosen = slot;
            break;
        }
        const float away = kinetra::length(enemies[slot].body.position - world.get_player().body.position);
        if (away > farthest) {
            farthest = away;
            chosen = slot;
        }
    }
    enemies[chosen].join(world);
    enemies[chosen].hunt(from);
    slot_ = chosen;
    came_ = true;
    call_.reset();
}

void Hunts::step(Simulation &world, const HunterView &view) {
    if (world.hunter()) {
        keep_near(world, view);
        return;
    }
    const double now = world.survival_seconds();
    if (slot_) {
        slot_.reset();
        rests_since_ = now;
    }
    if (world.round_over())
        return;
    const auto &settings = world.difficulty_settings();
    const double rest = came_ ? settings.later_hunter_seconds : settings.first_hunter_seconds;
    if (!call_ && now + notice_seconds >= rests_since_ + rest)
        announce(world, view);
    if (!call_)
        return;
    auto from = world.place_of(call_->from);
    const auto cell = Grid::cell_of(from);
    if (cell.row < 0 || world.grid().cell(cell.row, cell.column) != 0 || !may_enter(view, from)) {
        const auto place = entrance_beside(world, view, from);
        if (!place)
            return;
        from = *place;
        call_->from = world.absolute_cell(from);
    }
    if (now >= call_->arrives)
        send(world, from);
}
}
