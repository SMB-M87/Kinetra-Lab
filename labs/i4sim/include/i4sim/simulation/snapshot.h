#pragma once

#include "i4sim/simulation/simulation.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string_view>

namespace i4sim {

inline constexpr std::string_view snapshot_kind = "i4sim";
inline constexpr std::uint32_t snapshot_version = 5, changed_snapshot_version = 6;

void store_snapshot(std::ostream &out, const Simulation &simulation);
Simulation restored_snapshot(std::istream &in);

}
