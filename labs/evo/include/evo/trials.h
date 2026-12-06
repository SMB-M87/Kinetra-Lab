#pragma once
// Trials: one brain measured against another, each in a world of its own without a window.
// A duel founds a world with two lines and counts who is left; a foraging trial counts what
// copies of one brain eat when nothing else decides.
#include "evo/code.h"
#include "evo/world.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace evo {

/// Creatures per grazer and per hunter of a duel at its start.
inline constexpr int duel_grazers = 24, duel_hunters = 8;

/// What a duel starts from: its two founders and the settings of its world.
struct Duel {
    std::vector<Founder> founders;
    WorldSettings settings;
};

/// A duel between `duelists`: the first founds tribe 0 and the second tribe 1, each with
/// duel_grazers exact copies, or duel_hunters of a hunter, in a world of the default settings
/// without rescue, so a line that dies out has lost. The caller sets the habitat and whatever
/// else the duel is fought under. Throws std::invalid_argument for two hunters: a duel needs
/// a grazer.
Duel duel_between(const std::array<Decoded, 2> &duelists);

enum class DuelOutcome { first, draw, second };

/// The living of each side of a duel, against how many it started with.
struct DuelResult {
    std::array<std::size_t, 2> living{}, started{};

    /// The side with more living for each creature it started with wins.
    DuelOutcome outcome() const;
};

/// Counts `world`, the world of a duel with `founders`, as it stands.
DuelResult duel_result(const World &world, std::span<const Founder> founders);

/// Fights `duel` on `seed` for `seconds` simulated seconds and counts it.
DuelResult fight(const Duel &duel, std::uint32_t seed, double seconds);

/// Creatures, pieces of food at the start and pieces that grow every second in a foraging trial:
/// a minute offers 420 pieces at most.
inline constexpr int forage_creatures = 30, forage_food_at_start = 60;
inline constexpr float forage_food_per_second = 6;

/// Pieces of food that forage_creatures exact copies of `brain` eat in `seconds` simulated
/// seconds in `habitat` on `seed`, where nothing but finding food counts: no birth, no death,
/// no mutation, and living and moving cost nothing.
std::uint64_t forage(const Brain &brain, Habitat habitat, std::uint32_t seed, double seconds = 60);

} // namespace evo
