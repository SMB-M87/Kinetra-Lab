#include "dotio/frame/arrivals.h"

#include "dotio/simulation.h"

namespace dotio {
void Arrivals::before_streaming(Simulation &simulation) {
    auto &enemies = simulation.get_enemies();
    slots_.resize(enemies.get_size());
    for (std::size_t slot = 0; slot < slots_.size(); ++slot) {
        slots_[slot].generation = enemies[slot].generation();
        if (!enemies[slot].is_active)
            slots_[slot].arrived.reset();
    }
}

void Arrivals::after_streaming(Simulation &simulation, std::uint64_t tick) {
    auto &enemies = simulation.get_enemies();
    for (std::size_t slot = 0; slot < slots_.size(); ++slot)
        if (enemies[slot].is_active && enemies[slot].generation() != slots_[slot].generation)
            slots_[slot].arrived = tick;
}

std::optional<std::uint64_t> Arrivals::tick(std::size_t slot) const {
    return slot < slots_.size() ? slots_[slot].arrived : std::nullopt;
}
}
