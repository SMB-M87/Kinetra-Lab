#pragma once
#include <kinetra/simulation/avoidance.h>

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace kinetra_lab::testing {
inline constexpr std::array<std::pair<std::string_view, kinetra::GuaranteeMutation>, 3>
    guarantee_mutation_names{{
        {"none", kinetra::GuaranteeMutation::none},
        {"drop_hard_constraint", kinetra::GuaranteeMutation::drop_hard_constraint},
        {"minimax_relaxation", kinetra::GuaranteeMutation::minimax_relaxation},
    }};

inline constexpr std::string_view known_guarantee_mutations =
    R"("none", "drop_hard_constraint" or "minimax_relaxation")";

inline std::optional<kinetra::GuaranteeMutation> guarantee_mutation_of(std::string_view name) {
    for (const auto &[known, mutation] : guarantee_mutation_names)
        if (name == known)
            return mutation;
    return std::nullopt;
}
}
