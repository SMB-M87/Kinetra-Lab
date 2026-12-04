#include "demo/world/body_store.h"

#include <algorithm>
#include <stdexcept>

namespace demo {
using namespace kinetra;

BodyStore::BodyStore(float length_scale) : world_(4 * length_scale) {
    auto &contact = world_.contact_settings;
    // The model thresholds are lengths and speeds of the scene; every rounding guard is
    // relative to the magnitudes it compares (#244, D7), so none is scaled.
    contact.penetration_slop *= length_scale;
    contact.bounce_speed *= length_scale;
    contact.tolerances = ToleranceMode::relative;
}

bool BodyStore::moves(BodyHandle body) const noexcept {
    // A stale entry of mover_of_slot_ never matches: movers_ holds the handle with its
    // generation, and an index past the end names nothing.
    if (body.slot >= mover_of_slot_.size())
        return false;
    const std::size_t index = mover_of_slot_[body.slot];
    return index < movers_.size() && movers_[index] == body;
}

std::size_t BodyStore::mover_index(BodyHandle body) const {
    if (!moves(body))
        throw std::out_of_range("Simulation body handle names no mover");
    return mover_of_slot_[body.slot];
}

Body &BodyStore::moving_body(BodyHandle body) {
    if (!moves(body))
        throw std::out_of_range("Simulation body handle names no mover");
    return world_.body(body);
}

BodyHandle BodyStore::add_mover(const Body &body) {
    movers_.reserve(movers_.size() + 1); // Before the world changes.
    const auto handle = world_.insert(body);
    movers_.push_back(handle);
    index_movers(movers_.size() - 1);
    return handle;
}

void BodyStore::set_player(BodyHandle body) {
    if (!moves(body))
        throw std::invalid_argument("The player must be a mover");
    player_ = body;
}

void BodyStore::evict(std::span<const BodyHandle> evicted) {
    std::vector<bool> leaving(movers_.size());
    for (const auto body : evicted) {
        if (!moves(body) || body == player_ || leaving[mover_index(body)])
            throw std::invalid_argument("Only distinct movers other than the player can be evicted");
        leaving[mover_index(body)] = true;
    }
    for (const auto body : evicted)
        world_.remove(body);
    // The others keep their order, so only the movers after the first evicted one change
    // their mover index.
    std::size_t kept = 0;
    for (std::size_t i = 0; i < movers_.size(); ++i)
        if (!leaving[i])
            movers_[kept++] = movers_[i];
    movers_.resize(kept);
    const auto first = std::find(leaving.begin(), leaving.end(), true);
    index_movers(static_cast<std::size_t>(first - leaving.begin()));
}

void BodyStore::remove_terrain(BodyHandle body) {
    if (moves(body))
        throw std::invalid_argument("A mover is no terrain");
    world_.remove(body);
}

void BodyStore::arrange(std::span<const Body> movers, std::size_t player) {
    if (player >= movers.size())
        throw std::invalid_argument("Arranged player must be one of the movers");
    world_.clear();
    movers_.clear();
    for (const auto &body : movers)
        movers_.push_back(world_.insert(body));
    index_movers(0);
    player_ = movers_[player];
}

void BodyStore::index_movers(std::size_t first) {
    for (std::size_t i = first; i < movers_.size(); ++i) {
        const auto slot = movers_[i].slot;
        if (slot >= mover_of_slot_.size())
            mover_of_slot_.resize(slot + 1);
        mover_of_slot_[slot] = i;
    }
}
void BodyStore::translate_movers(kinetra::Vec2 offset) {
    for (const auto mover : movers_) {
        auto &position = world_.body(mover).position;
        if (offset.x != 0)
            position.x += offset.x;
        if (offset.y != 0)
            position.y += offset.y;
    }
}
} // namespace demo
