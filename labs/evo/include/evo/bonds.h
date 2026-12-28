#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

struct BondActs {
    bool stays_near{}, shares{}, calls{};
    bool any() const { return stays_near || shares || calls; }
    bool operator==(const BondActs &) const = default;
};

std::string acts_name(const BondActs &acts);
std::optional<BondActs> acts_named(std::string_view names);

struct BondSettings {
    bool on{false};
    float reach{3};
    float closeness{0.05f}, fire{0.05f}, meal{0.1f};
    float fading{0.01f};
    float bond{0.5f};
    bool two_parents{false};
    float preference_drift{0.1f};
    BondActs acts{};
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
