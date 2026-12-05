#pragma once
// The fields that an experiment file and a tuning file share, read alike: the seeds and the
// gates. Internal to kinetra_bench_core; experiment_file.cpp defines them.
#include "bench/experiment_file.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <vector>

namespace bench::detail {
/// Keeps an object's keys in the file's order, so the variants run in the order written.
using Json = nlohmann::ordered_json;

/// A list of seeds or a range `{"from", "count"}`, as an experiment's `seeds`. Throws
/// std::runtime_error naming the problem.
std::vector<std::uint32_t> parse_seeds(const Json &seeds);

/// One entry of a list of gates, which may not name a metric of `earlier` again. Throws
/// std::runtime_error naming the problem.
Gate parse_gate(const Json &gate, const std::vector<Gate> &earlier);
} // namespace bench::detail
