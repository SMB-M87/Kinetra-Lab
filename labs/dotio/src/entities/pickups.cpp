#include "dotio/entities/pickups.h"

#include "dotio/entities/crates.h"
#include "dotio/entities/player.h"
#include "dotio/moments.h"
#include "dotio/navigation/grid.h"

#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/dead_end.h>
#include <kinetra/simulation/distance_field.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <random>
#include <string>

namespace dotio {
namespace {
constexpr std::uint32_t gift_stream = 0x47494654;
constexpr int gift_shares = 9, mana_shares = 4, health_shares = 2;
constexpr int kinds_drawn = 3;
constexpr std::array<GiftTraits, gift_kinds.size()> traits{
    GiftTraits{"mana", "MANA", 30, &Player::mana, &Player::max_mana, gift_color::mana},
    GiftTraits{"health", "HEALTH", 25, &Player::health, &Player::max_health, gift_color::health}};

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

int Gift::portions() const {
    return large ? Pickups::large_portions : 1;
}

float Gift::radius() const {
    return large ? Pickups::large_radius : Pickups::radius;
}

std::string taken_text(GiftKind kind, int gifts) {
    const auto &traits = traits_of(kind);
    return "+" + std::to_string(static_cast<int>(traits.amount) * gifts) + " " + std::string(traits.given);
}

GiftKind draw_gift_kind(std::mt19937 &random) {
    return kinetra::uniform_index(random, kinds_drawn) == 0 ? GiftKind::health : GiftKind::mana;
}

std::optional<DeadEnd> dead_end_at(const Grid &grid, std::uint32_t seed, math::GridEntry cell) {
    const auto open = [&](kinetra::GridCell at) { return grid.terrain_cell(seed, at.row, at.column) == 0; };
    if (kinetra::dead_end_length({cell.row, cell.column}, 1, open) == 0)
        return std::nullopt;
    return DeadEnd{cell, gift_of(seed, cell)};
}

std::vector<DeadEnd> dead_ends_of(const Grid &grid, std::uint32_t seed, math::GridEntry corner) {
    std::vector<DeadEnd> ends;
    for (int row = 0; row < Grid::rows; ++row)
        for (int column = 0; column < Grid::columns; ++column)
            if (const auto end = dead_end_at(grid, seed, {row + corner.row, column + corner.column}))
                ends.push_back(*end);
    return ends;
}

void Pickups::clear() {
    gifts_.clear();
    taken_.clear();
    low_mana_ticks_ = 0;
    aid_pause_ = 0;
}

void Pickups::drop(GiftKind kind, kinetra::Vec2 at, bool large) {
    add({.kind = kind, .position = at, .lasts = dropped_ticks, .ticks_left = dropped_ticks, .large = large});
}

void Pickups::drop_from_kill(kinetra::Vec2 at, float chance, std::mt19937 &random) {
    if (kinetra::uniform_unit(random) >= chance)
        return;
    drop(draw_gift_kind(random), at);
}

void Pickups::drop_from_elite(kinetra::Vec2 at, std::mt19937 &random) {
    drop(draw_gift_kind(random), at, true);
}

void Pickups::populate(std::span<const DeadEnd> ends, math::GridEntry corner) {
    std::erase_if(gifts_, [](const Gift &gift) { return gift.dead_end.has_value(); });
    for (const auto &end : ends) {
        if (!end.gift || std::ranges::find(taken_, end.cell) != taken_.end())
            continue;
        gifts_.push_back(
            {.kind = *end.gift,
             .position = Grid::center_of({end.cell.row - corner.row, end.cell.column - corner.column}),
             .dead_end = end.cell});
    }
}

void Pickups::shift(kinetra::Vec2 shift) {
    for (auto &gift : gifts_)
        gift.position -= shift;
    std::erase_if(gifts_,
                  [](const Gift &gift) { return !gift.dead_end && Grid::cell_of(gift.position).row < 0; });
}

void Pickups::take(Player &player, Moments &moments) {
    std::erase_if(gifts_, [&](const Gift &gift) {
        const auto &given = traits_of(gift.kind);
        if (player.*given.value >= player.*given.most ||
            kinetra::length(gift.position - player.body.position) > gift.radius() + player.body.radius)
            return false;
        player.*given.value =
            std::min(player.*given.most, player.*given.value + given.amount * float(gift.portions()));
        if (gift.dead_end)
            taken_.push_back(*gift.dead_end);
        moments.add({.kind = MomentKind::gift,
                     .at = gift.position,
                     .color = given.color,
                     .gift = gift.kind,
                     .portions = gift.portions(),
                     .size = gift.radius() / radius});
        return true;
    });
}

void Pickups::run_out() {
    for (auto &gift : gifts_)
        if (gift.runs_out())
            --gift.ticks_left;
    std::erase_if(gifts_, [](const Gift &gift) { return gift.runs_out() && gift.ticks_left <= 0; });
}

void Pickups::aid(const Player &player, const Grid &grid, const Crates &crates, std::mt19937 &random) {
    aid_pause_ = std::max(aid_pause_ - 1, 0);
    low_mana_ticks_ = player.mana < aid_mana ? std::min(low_mana_ticks_ + 1, aid_wait_ticks) : 0;
    if (low_mana_ticks_ < aid_wait_ticks || aid_pause_ > 0)
        return;
    low_mana_ticks_ = 0;
    const auto lies_on = [](kinetra::Vec2 place, kinetra::Vec2 other, float reach) {
        return kinetra::length(place - other) < radius + reach;
    };
    const auto &floor = grid.navigation();
    const kinetra::DistanceField walk(floor, player.body.position);
    std::vector<kinetra::Vec2> places;
    for (int cell = 0; cell < floor.width() * floor.height(); ++cell) {
        if (!walk.reachable(cell) || walk.time(cell) < double(aid_nearest) * Grid::cell_size ||
            walk.time(cell) > double(aid_farthest) * Grid::cell_size)
            continue;
        const auto place = floor.center(cell);
        if (std::ranges::none_of(crates.all(),
                                 [&](const Crates::Crate &crate) {
                                     return lies_on(place, crate.body.position, crate.body.radius);
                                 }) &&
            std::ranges::none_of(
                gifts_, [&](const Gift &gift) { return lies_on(place, gift.position, gift.radius()); }))
            places.push_back(place);
    }
    if (places.empty())
        return;
    aid_pause_ = aid_pause_ticks;
    drop(GiftKind::mana, places[std::size_t(kinetra::uniform_index(random, int(places.size())))]);
}
}
