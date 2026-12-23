#pragma once

#include "skatepark/park.h"
#include "skatepark/pieces.h"
#include "skatepark/rider.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace skatepark {

struct ParkChange {
    std::vector<std::optional<std::size_t>> kept;
    bool land{}, around{};
};

ParkChange park_change(const Park &before, const Park &after);
void change_scene(ParkScene &place, const Park &after, const ParkChange &change);

std::optional<std::size_t> part_of(const ParkScene &place, kinetra::SolidHandle solid);
std::optional<std::size_t> part_under(const ParkScene &place, kinetra::Vec2 at);

Spot nearest_start(const Park &park, const ParkScene &place, const Spot &wanted);

struct Room {
    float at_board{}, at_head{};
    std::vector<Part> parts{};
    std::vector<std::vector<kinetra::SolidHandle>> solids{};
};

Room room_around(const Park &park, const ParkScene &place, const RiderState &ride);
Rider ride_on(const Park &park, const ParkScene &place, const Rider &rider, const Spot &start,
              const Room &before);

}
