#pragma once
#include <kinetra/simulation/path_smoothing.h>

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace kinetra_lab::testing {
inline constexpr std::array<std::pair<std::string_view, kinetra::PathSmoothing>, 7> path_smoothing_names{{
    {"none", kinetra::PathSmoothing::none},
    {"shortcut", kinetra::PathSmoothing::shortcut},
    {"funnel", kinetra::PathSmoothing::funnel},
    {"catmull_rom", kinetra::PathSmoothing::catmull_rom},
    {"funnel_catmull_rom", kinetra::PathSmoothing::funnel_catmull_rom},
    {"chaikin", kinetra::PathSmoothing::chaikin},
    {"fillet", kinetra::PathSmoothing::fillet},
}};

inline constexpr std::string_view known_path_smoothing =
    R"("none", "shortcut", "funnel", "catmull_rom", "funnel_catmull_rom", "chaikin" or "fillet")";

inline std::optional<kinetra::PathSmoothing> path_smoothing_of(std::string_view name) {
    for (const auto &[known, method] : path_smoothing_names)
        if (name == known)
            return method;
    return std::nullopt;
}
}
