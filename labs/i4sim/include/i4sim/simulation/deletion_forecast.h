#pragma once
#include "i4sim/blueprint/floor_edit.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace i4sim {
class Simulation;

enum class OrderNext {
    goes_to_station,
    waits_for_station,
    no_station,
    no_station_in_reach,
    waits_for_repair,
    makes_way_first,
    next_free_mover,
    no_mover,
};
struct OrderForecast {
    std::uint64_t order{};
    OrderNext next{};
    std::string station;
    bool operator==(const OrderForecast &) const = default;
};

std::optional<std::vector<OrderForecast>> deletion_forecast(const Simulation &run, const Blueprint &floor,
                                                            Piece piece);
}
