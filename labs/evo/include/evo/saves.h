#pragma once

#include "evo/world.h"

#include <kinetra_lab/storage.h>

#include <cstdint>
#include <string>

namespace evo::saves {

[[nodiscard]] std::string generation_name(const std::string &stamp, std::uint32_t seed,
                                          std::uint64_t seconds);
[[nodiscard]] std::string world_name(const std::string &stamp, std::uint64_t ticks);

std::string save_generation(kinetra_lab::Store &store, const World &world, const std::string &stamp,
                            std::uint64_t seconds);
std::string save_world(kinetra_lab::Store &store, const World &world, const std::string &stamp);

}
