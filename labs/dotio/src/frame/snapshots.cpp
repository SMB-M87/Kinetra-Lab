#include "dotio/frame/snapshots.h"

#include "dotio/simulation.h"

namespace dotio {
std::vector<StaticObject *> moving_objects(Simulation &simulation) {
    std::vector<StaticObject *> result{&simulation.get_player()};
    for (auto &enemy : simulation.get_enemies())
        result.push_back(&enemy);
    for (auto &arrow : simulation.get_arrows())
        result.push_back(&arrow);
    result.push_back(&simulation.ally());
    for (auto &bolt : simulation.get_ally_bolts())
        result.push_back(&bolt);
    for (auto &bolt : simulation.get_bolts())
        result.push_back(&bolt);
    return result;
}

std::vector<std::optional<kinetra::Vec2>> moving_positions(Simulation &simulation) {
    const auto offset = simulation.world_offset();
    std::vector<std::optional<kinetra::Vec2>> result;
    for (const auto *object : moving_objects(simulation))
        result.push_back(object->is_active ? std::optional{object->body.position + offset} : std::nullopt);
    return result;
}
}
