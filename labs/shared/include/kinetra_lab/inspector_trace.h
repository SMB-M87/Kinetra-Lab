#pragma once

#include "kinetra_lab/arguments.h"

#include <kinetra/view/inspector.h>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>

namespace kinetra_lab {
/// The whole of `value` as a `Number` (number_argument), for the values of `--inspect`,
/// `--ticks` and `--seed`; the error names the value.
template <typename Number> Number inspector_argument(std::string_view value) {
    return number_argument<Number>(value, "Invalid numeric argument: " + std::string(value));
}

/// Write one JSON record for the completed tick. A missing snapshot writes null groups
/// for a requested agent that is absent at this tick.
inline void write_inspector_tick(std::ostream &output, std::uint64_t tick, std::string_view id,
                                 const kinetra::InspectorSnapshot *snapshot) {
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
    output << Json{{"tick", tick}, {"id", id}, {"groups", std::move(groups)}}.dump() << '\n';
}
} // namespace kinetra_lab
