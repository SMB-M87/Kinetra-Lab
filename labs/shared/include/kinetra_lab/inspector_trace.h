#pragma once

#include "kinetra_lab/arguments.h"

#include <kinetra/view/inspector.h>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <ostream>
#include <span>
#include <string>
#include <string_view>

namespace kinetra_lab {
/// The whole of `value` as a `Number` (number_argument), for the values of `--inspect`,
/// `--ticks` and `--seed`; the error names the value.
template <typename Number> Number inspector_argument(std::string_view value) {
    return number_argument<Number>(value, "Invalid numeric argument: " + std::string(value));
}

/// Write one JSON record for the completed tick. A missing snapshot writes null groups
/// for a requested agent that is absent at this tick. While a system of the tick is off
/// (kinetra_lab::systems_off), the record also holds `"systems off"`, the labels of those
/// systems in tick order; a record of a run with every system on has no such field.
inline void write_inspector_tick(std::ostream &output, std::uint64_t tick, std::string_view id,
                                 const kinetra::InspectorSnapshot *snapshot,
                                 std::span<const std::string_view> systems_off = {}) {
    using Json = nlohmann::json;
    Json groups;
    if (snapshot) {
        groups = Json::array();
        for (const auto &group : snapshot->groups) {
            Json rows = Json::array();
            for (const auto &row : group.rows)
                rows.push_back({{"label", row.label}, {"value", row.value}});
            groups.push_back({{"heading", group.heading}, {"rows", std::move(rows)}});
        }
    }
    Json record{{"tick", tick}, {"id", id}, {"groups", std::move(groups)}};
    if (!systems_off.empty())
        record["systems off"] = systems_off;
    output << record.dump() << '\n';
}
} // namespace kinetra_lab
