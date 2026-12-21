#pragma once
#include "bench/experiment_file.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <vector>

namespace bench::detail {
using Json = nlohmann::ordered_json;

std::vector<std::uint32_t> parse_seeds(const Json &seeds);

Gate parse_gate(const Json &gate, const std::vector<Gate> &earlier);
}
