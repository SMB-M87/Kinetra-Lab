#pragma once

#include "demo/simulation.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string_view>

namespace demo {

inline constexpr std::string_view snapshot_kind = "demo";
inline constexpr std::uint32_t snapshot_version = 4;

void store_snapshot(std::ostream &out, const Simulation &simulation, std::uint64_t tick);
Simulation restored_snapshot(std::istream &in);

}
