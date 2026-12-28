#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace evo {

struct BondSettings {
    bool on{false};
    float reach{3};
    float closeness{0.05f}, fire{0.05f}, meal{0.1f};
    float fading{0.01f};
    float bond{0.5f};
    bool two_parents{false};
    float preference_drift{0.1f};
};

void validate(const BondSettings &settings);

inline constexpr std::size_t most_known = 6;

inline constexpr float full_share = 0.98f;

struct Acquaintance {
    std::uint32_t id{};
    float familiarity{};
    bool operator==(const Acquaintance &) const = default;
};

struct Meeting {
    std::uint32_t id{};
    float distance{}, gain{};
};

float familiarity_with(std::span<const Acquaintance> known, std::uint32_t id);
void remember(std::vector<Acquaintance> &known, std::vector<Meeting> met, const BondSettings &settings,
              std::span<const std::uint32_t> one_sided = {});

}
