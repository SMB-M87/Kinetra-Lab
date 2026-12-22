#include "dotio/entities/pickups.h"

#include "dotio/entities/player.h"
#include "dotio/moments.h"
#include "dotio/navigation/grid.h"

#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/dead_end.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <random>

namespace dotio {
namespace {
constexpr std::uint32_t gift_stream = 0x47494654;
constexpr int gift_shares = 9, mana_shares = 4, health_shares = 2;
constexpr std::array<GiftTraits, 2> traits{
    GiftTraits{"mana", "+30 MANA", 30, &Player::mana, &Player::max_mana, gift_color::mana},
    GiftTraits{"health", "+25 HEALTH", 25, &Player::health, &Player::max_health, gift_color::health}};

std::optional<GiftKind> gift_of(std::uint32_t seed, math::GridEntry cell) {
    std::seed_seq sequence{seed, gift_stream, std::uint32_t(cell.row), std::uint32_t(cell.column)};
    std::mt19937 random(sequence);
    const int share = kinetra::uniform_index(random, gift_shares);
    if (share < mana_shares)
        return GiftKind::mana;
    if (share < mana_shares + health_shares)
        return GiftKind::health;
    return std::nullopt;
}
}

const GiftTraits &traits_of(GiftKind kind) {
    return traits.at(static_cast<std::size_t>(kind));
}

std::optional<DeadEnd> dead_end_at(const Grid &grid, std::uint32_t seed, math::GridEntry cell) {
    const auto open = [&](kinetra::GridCell at) { return grid.terrain_cell(seed, at.row, at.column) == 0; };
    if (kinetra::dead_end_length({cell.row, cell.column}, 1, open) == 0)
        return std::nullopt;
    return DeadEnd{cell, gift_of(seed, cell)};
}

void Pickups::clear() {
    gifts_.clear();
    taken_.clear();
}

void Pickups::populate(const Grid &grid, std::uint32_t seed, math::GridEntry corner) {
    std::erase_if(gifts_, [](const Gift &gift) { return gift.dead_end.has_value(); });
    for (int row = 0; row < Grid::rows; ++row)
        for (int column = 0; column < Grid::columns; ++column) {
            const auto end = dead_end_at(grid, seed, {row + corner.row, column + corner.column});
            if (!end || !end->gift || std::ranges::find(taken_, end->cell) != taken_.end())
                continue;
            gifts_.push_back(
                {.kind = *end->gift, .position = Grid::center_of({row, column}), .dead_end = end->cell});
        }
}

void Pickups::shift(kinetra::Vec2 shift) {
    for (auto &gift : gifts_)
        gift.position -= shift;
}

void Pickups::take(Player &player, Moments &moments) {
    std::erase_if(gifts_, [&](const Gift &gift) {
        const auto &given = traits_of(gift.kind);
        if (player.*given.value >= player.*given.most ||
            kinetra::length(gift.position - player.body.position) > radius + player.body.radius)
            return false;
        player.*given.value = std::min(player.*given.most, player.*given.value + given.amount);
        if (gift.dead_end)
            taken_.push_back(*gift.dead_end);
        moments.add({.kind = MomentKind::gift, .at = gift.position, .color = given.color, .gift = gift.kind});
        return true;
    });
}
}
