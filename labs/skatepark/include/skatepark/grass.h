#pragma once

#include "skatepark/park.h"

#include <cstddef>
#include <span>
#include <vector>

namespace skatepark {

bool under_the_grass(const Park &park, const Part &part);
std::vector<std::size_t> floors_hidden_by_the_grass(const Park &park, std::span<const std::size_t> changed);

}
