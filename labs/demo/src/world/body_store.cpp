#include "demo/world/body_store.h"

#include <stdexcept>

namespace demo {
using namespace kinetra;

Body &BodyStore::moving_body(std::size_t id) {
    if (id >= moving_count_)
        throw std::out_of_range("Simulation body id is not a moving body");
    return world_.body(id);
}

void BodyStore::keep_only(std::span<const Body> movers) {
    world_.clear();
    for (const auto &body : movers)
        world_.add(body);
}

void BodyStore::load_terrain(std::span<const Body> terrain) {
    moving_count_ = world_.bodies().size();
    for (const auto &body : terrain)
        world_.add(body);
}

std::vector<std::size_t> BodyStore::remove(const std::vector<bool> &discard) {
    // Compact the movers and remap every handle at once; the terrain is loaded again later.
    std::vector<std::size_t> remap(moving_count_);
    std::vector<Body> retained;
    for (std::size_t i = 0; i < moving_count_; ++i)
        if (!discard[i]) {
            remap[i] = retained.size();
            retained.push_back(world_.body(i));
        }
    player_ = remap[player_];
    keep_only(retained);
    moving_count_ = retained.size();
    return remap;
}

void BodyStore::arrange(std::span<const Body> movers, std::size_t player, std::span<const Body> terrain) {
    world_.clear();
    for (const auto &body : movers)
        world_.add(body);
    for (const auto &body : terrain)
        world_.add(body);
    moving_count_ = movers.size();
    player_ = player;
}
} // namespace demo
