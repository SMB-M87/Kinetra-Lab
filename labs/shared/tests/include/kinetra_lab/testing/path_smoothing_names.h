#pragma once
// The path smoothing methods by the names a bench variant's `paths.pathSmoothing` gives them
// (#247), shared by Demo's and Dotio's bench adapters.
#include <kinetra/simulation/path_smoothing.h>

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace kinetra_lab::testing {
/// kinetra::PathSmoothing's enumerators by name.
inline constexpr std::array<std::pair<std::string_view, kinetra::PathSmoothing>, 7> path_smoothing_names{{
    {"none", kinetra::PathSmoothing::none},
    {"shortcut", kinetra::PathSmoothing::shortcut},
    {"funnel", kinetra::PathSmoothing::funnel},
    {"catmull_rom", kinetra::PathSmoothing::catmull_rom},
    {"funnel_catmull_rom", kinetra::PathSmoothing::funnel_catmull_rom},
    {"chaikin", kinetra::PathSmoothing::chaikin},
    {"fillet", kinetra::PathSmoothing::fillet},
}};

/// The names for an error message.
inline constexpr std::string_view known_path_smoothing =
    R"("none", "shortcut", "funnel", "catmull_rom", "funnel_catmull_rom", "chaikin" or "fillet")";

/// The method `name` names, if any.
inline std::optional<kinetra::PathSmoothing> path_smoothing_of(std::string_view name) {
    for (const auto &[known, method] : path_smoothing_names)
        if (name == known)
            return method;
    return std::nullopt;
}
} // namespace kinetra_lab::testing
