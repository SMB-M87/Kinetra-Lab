#include "dotio/entities/ally.h"

#include "dotio/entities/enemy.h"
#include "dotio/moments.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <limits>

namespace dotio {
namespace {
constexpr float waypoint_reach = 0.666f * Grid::cell_size;
constexpr float walking = 0.5f;
}

Ally::Ally(Simulation *world) : PhysicsObject(60, radius, 0.2f, 0.2f, {}, 0, false), simulation_(world) {
}

void Ally::free(const kinetra::Vec2 at) {
    body.position = at;
    body.velocity = {};
    is_active = true;
    route_.stop();
    facing_ = {1, 0};
    hits_left_ = full_hits;
    shot_wait_ = 0;
    gift_wait_ = ticks_per_gift;
    enter<Follow>();
}

void Ally::leave() {
    is_active = false;
    body.velocity = {};
    route_.stop();
    enter<Held>();
}

void Ally::hit() {
    if (--hits_left_ > 0)
        return;
    body.velocity = {};
    simulation_->add_moment(
        {.kind = MomentKind::ally_fallen, .at = body.position, .color = ally_color::ally});
    enter<Fall>();
}

void Ally::tick() {
    if (standing() && !simulation_->round_over())
        if (const auto *cage = simulation_->cages().closed_at(simulation_->get_player()))
            simulation_->add_moment({.kind = MomentKind::cage_closed, .at = cage->position});
    states_.visit([&](auto &state) { state.decide(*this); });
}

void Ally::update(const float delta) {
    if (!is_active)
        return;
    shot_wait_ = std::max(shot_wait_ - 1, 0);
    gift_wait_ = std::max(gift_wait_ - 1, 0);
    states_.visit([&](auto &state) { state.execute(*this, delta); });
}

void Ally::shift(const kinetra::Vec2 shift) {
    if (!is_active)
        return;
    body.position -= shift;
    route_.translate(-shift);
}

const Enemy *Ally::nearest_enemy() const {
    const Enemy *nearest = nullptr;
    float closest = sight;
    for (const auto &enemy : simulation_->get_enemies()) {
        if (!enemy.is_active || enemy.frozen)
            continue;
        const float distance = kinetra::length(enemy.body.position - body.position);
        if (distance > closest)
            continue;
        if (kinetra::Vec2 wall{};
            simulation_->grid().is_intersecting_any_cell({body.position, enemy.body.position}, wall))
            continue;
        closest = distance;
        nearest = &enemy;
    }
    return nearest;
}

bool Ally::sees_way_to(const kinetra::Vec2 point) const {
    return simulation_->grid().navigation().clear(body.position, point, {body.radius, body.radius});
}

void Ally::rejoin_player() {
    body.position = simulation_->get_player().body.position;
    body.velocity = {};
    route_.stop();
}

void Ally::find_way() {
    const auto goal = simulation_->get_player().body.position;
    if (kinetra::length(goal - body.position) > farthest) {
        rejoin_player();
        return;
    }
    if (sees_way_to(goal)) {
        route_.stop();
        return;
    }
    if (route_.following() && Grid::cell_of(*route_.goal()) == Grid::cell_of(goal))
        return;
    route_.follow(plan_route(simulation_->grid(), body.position, goal));
    if (!route_.following())
        rejoin_player();
}

void Ally::walk(const float delta) {
    auto to = simulation_->get_player().body.position;
    const bool arrived = !route_.following() && kinetra::length(to - body.position) <= beside;
    if (route_.following())
        to = route_.advance(body.position, delta, FollowRoute{waypoint_reach});
    if (!arrived)
        apply_force(kinetra::normalized(to - body.position) * (force * delta), 0.5f * get_mass());
    PhysicsObject::update(delta);
    simulation_->grid().handle_grid_collision(*this);
    if (is<Follow>() && kinetra::length(body.velocity) > walking)
        facing_ = kinetra::normalized(body.velocity);
}

void Ally::shoot(const Enemy &enemy) {
    const auto toward = enemy.body.position - body.position;
    if (kinetra::length(toward) > 0)
        facing_ = kinetra::normalized(toward);
    if (shot_wait_ > 0)
        return;
    shot_wait_ = ticks_per_shot;
    simulation_->add_ally_bolt(body.position, facing_ * shot_speed);
}

void Ally::leave_gift() {
    if (gift_wait_ > 0 || simulation_->round_over())
        return;
    gift_wait_ = ticks_per_gift;
    simulation_->drop_ally_gift(body.position, gift_chance);
}
}
