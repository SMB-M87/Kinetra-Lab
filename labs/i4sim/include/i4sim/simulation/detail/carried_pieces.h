#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace i4sim {
struct Blueprint;
}

namespace i4sim::detail {
struct CarriedUnits {
    std::vector<std::optional<std::size_t>> numbers;
    std::vector<bool> moved;
    std::size_t added{};

    std::optional<std::size_t> number(std::optional<std::size_t> before) const {
        return before ? numbers.at(*before) : std::nullopt;
    }
    bool changed(std::optional<std::size_t> before) const {
        return before && (!numbers.at(*before) || moved[*before]);
    }
};

struct CarriedPieces {
    CarriedUnits movers, stations;
};
CarriedPieces carried_pieces(const Blueprint &running, Blueprint &wanted);
}
