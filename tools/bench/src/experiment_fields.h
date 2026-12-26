#pragma once
#include "bench/experiment_file.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace bench::detail {
using Json = nlohmann::ordered_json;

std::vector<std::uint32_t> parse_seeds(const Json &seeds);

std::vector<std::string> parse_scenarios(const Json &scenarios, const std::string &what = "scenarios");

void require_scenarios(const std::vector<Gate> &gates, const std::vector<std::string> &known);

Gate parse_gate(const Json &gate, const std::vector<Gate> &earlier);
}
