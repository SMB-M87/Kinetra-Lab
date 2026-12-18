#pragma once

#include "evo/world.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string_view>

namespace evo {

inline constexpr std::string_view snapshot_kind = "evo";
inline constexpr std::uint32_t snapshot_version = 1;

void store_snapshot(std::ostream &out, const World &world);
World restored_snapshot(std::istream &in, const WorldSettings &rules);

}
