#pragma once
#include "evo/code.h"
#include "evo/world.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace evo {

inline constexpr int duel_grazers = 24, duel_hunters = 8;

struct Duel {
    std::vector<Founder> founders;
    WorldSettings settings;
};

Duel duel_between(const std::array<Decoded, 2> &duelists);

enum class DuelOutcome { first, draw, second };

struct DuelResult {
    std::array<std::size_t, 2> living{}, started{};

    DuelOutcome outcome() const;
};

DuelResult duel_result(const World &world, std::span<const Founder> founders);

DuelResult fight(const Duel &duel, std::uint32_t seed, double seconds);

inline constexpr int forage_creatures = 30, forage_food_at_start = 60;
inline constexpr float forage_food_per_second = 6;

std::uint64_t forage(const Brain &brain, Habitat habitat, std::uint32_t seed, double seconds = 60);

}
