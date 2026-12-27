#include "dotio/ai/ally_state.h"

#include "dotio/entities/ally.h"
#include "dotio/simulation.h"

namespace dotio {
void Held::decide(Ally &ally) {
    auto &world = ally.simulation();
    if (world.round_over())
        return;
    if (const auto *cage = world.cages().closed_at(world.get_player()))
        world.free_ally(*cage);
}

void Held::execute(Ally &, float) {
}

void Follow::decide(Ally &ally) {
    ally.find_way();
    if (ally.nearest_enemy())
        ally.enter<Fight>();
    else
        ally.leave_gift();
}

void Follow::execute(Ally &ally, const float delta) {
    ally.walk(delta);
}

void Fight::decide(Ally &ally) {
    ally.find_way();
    if (const auto *enemy = ally.nearest_enemy())
        ally.shoot(*enemy);
    else
        ally.enter<Follow>();
}

void Fight::execute(Ally &ally, const float delta) {
    ally.walk(delta);
}

void Fall::decide(Ally &) {
}

void Fall::execute(Ally &ally, float) {
    if (--ticks_left <= 0)
        ally.leave();
}
}
