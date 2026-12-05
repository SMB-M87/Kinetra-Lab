#pragma once
// The guarantee mutations by the names a bench variant's `geometry.guaranteeMutation` gives them
// (#245, step 9), shared by i4sim's and Demo's bench adapters.
#include <kinetra/simulation/avoidance.h>

#include <array>
#include <optional>
#include <string_view>
#include <utility>

namespace kinetra_lab::testing {
/// kinetra::GuaranteeMutation's enumerators by name.
inline constexpr std::array<std::pair<std::string_view, kinetra::GuaranteeMutation>, 3>
    guarantee_mutation_names{{
        {"none", kinetra::GuaranteeMutation::none},
        {"drop_hard_constraint", kinetra::GuaranteeMutation::drop_hard_constraint},
        {"minimax_relaxation", kinetra::GuaranteeMutation::minimax_relaxation},
    }};

/// The names for an error message.
inline constexpr std::string_view known_guarantee_mutations =
    R"("none", "drop_hard_constraint" or "minimax_relaxation")";

/// The mutation `name` names, if any.
inline std::optional<kinetra::GuaranteeMutation> guarantee_mutation_of(std::string_view name) {
    for (const auto &[known, mutation] : guarantee_mutation_names)
        if (name == known)
            return mutation;
    return std::nullopt;
}
} // namespace kinetra_lab::testing
