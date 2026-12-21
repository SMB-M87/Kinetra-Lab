#pragma once
#include "evo/world.h"

#include <cstddef>
#include <string_view>

namespace evo {

std::string_view stored_open_world_text();

World stored_open_world(const WorldSettings &rules = {});

std::string_view stored_open_world_hunter_text();

Founder stored_open_world_hunter();

std::size_t admit_release_graduates(World &world);

}
