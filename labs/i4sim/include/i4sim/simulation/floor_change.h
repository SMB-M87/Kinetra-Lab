#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

namespace i4sim {
struct Blueprint;
class Simulation;

struct FloorChange {
    std::uint64_t tick{};
    std::size_t added{}, moved{}, removed{};
    friend bool operator==(const FloorChange &, const FloorChange &) = default;
};

enum class FloorConflict {
    mover_there,
    mover_parks,
    mover_outside,
    mover_without_room,
    station_stop,
    aisle_closed,
    aisle_scheduled,
    settings,
};
struct ChangeRefusal {
    FloorConflict conflict{};
    std::string mover;
    friend bool operator==(const ChangeRefusal &, const ChangeRefusal &) = default;
};
struct FloorChangeRefused : std::invalid_argument {
    explicit FloorChangeRefused(ChangeRefusal why);
    ChangeRefusal refusal;
};

std::optional<ChangeRefusal> change_refusal(const Simulation &run, Blueprint wanted);
std::optional<ChangeRefusal> step_refusal(const Simulation &run, const Blueprint &from,
                                          const Blueprint &wanted);
Blueprint standing_floor(const Simulation &run, Blueprint floor);

Simulation changed_floor(const Simulation &simulation, Blueprint floor);
Simulation trial_of_change(const Simulation &simulation, Blueprint floor);
}
