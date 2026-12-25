#include "dotio/entities/crates.h"

#include "dotio/navigation/grid.h"

#include <kinetra/simulation/collision_grid.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace dotio {
namespace {
constexpr std::uint32_t crate_stream = 0x43524154;
constexpr int crates_per_gift = 3;
constexpr int margin = 6;
constexpr float crate_radius = 24;
constexpr float contact_reach = 60;
static_assert(contact_reach > 2 * crate_radius);

bool same_motion(const kinetra::Body &a, const kinetra::Body &b) {
    return a.position == b.position && a.velocity == b.velocity && a.angle == b.angle &&
           a.angular_velocity == b.angular_velocity;
}

bool laid_in(int place, int most) {
    return place >= margin && place < most - margin;
}

Crates::Crate laid(std::uint32_t seed, math::GridEntry cell, math::GridEntry corner) {
    kinetra::Body body;
    body.position = Grid::center_of({cell.row - corner.row, cell.column - corner.column});
    body.mass = 25;
    body.radius = crate_radius;
    body.friction = 0.25f;
    body.restitution = 0.3f;
    return {.row = cell.row, .column = cell.column, .body = body, .gift = crate_gift(seed, cell)};
}
}

std::optional<GiftKind> crate_gift(std::uint32_t seed, math::GridEntry cell) {
    std::seed_seq sequence{seed, crate_stream, std::uint32_t(cell.row), std::uint32_t(cell.column)};
    std::mt19937 random(sequence);
    if (kinetra::uniform_index(random, crates_per_gift) != 0)
        return std::nullopt;
    return draw_gift_kind(random);
}

void Crates::clear() {
    crates_.clear();
    broken_.clear();
}

void Crates::populate(const Grid &grid, std::uint32_t seed, math::GridEntry corner) {
    for (int row = margin; row < Grid::rows - margin; ++row)
        for (int col = margin; col < Grid::columns - margin; ++col) {
            const math::GridEntry cell{row + corner.row, col + corner.column};
            if ((cell.row % 32 + 32) % 32 != 18 || (cell.column % 32 + 32) % 32 != 18)
                continue;
            if (std::ranges::any_of(crates_, [&](const Crate &crate) {
                    return crate.row == cell.row && crate.column == cell.column;
                }))
                continue;
            if (grid.cell(row, col) || std::ranges::find(broken_, cell) != broken_.end())
                continue;
            crates_.push_back(laid(seed, cell, corner));
        }
}

void Crates::mend(const Grid &grid, std::uint32_t seed, math::GridEntry corner) {
    for (auto &crate : crates_)
        crate.hits = 0;
    for (const auto &cell : std::exchange(broken_, {})) {
        const int row = cell.row - corner.row, column = cell.column - corner.column;
        if (laid_in(row, Grid::rows) && laid_in(column, Grid::columns) && !grid.cell(row, column))
            crates_.push_back(laid(seed, cell, corner));
    }
}

void Crates::shift(kinetra::Vec2 shift) {
    for (auto &crate : crates_)
        crate.body.position -= shift;
    std::erase_if(crates_, [](const Crate &crate) {
        return crate.body.position.x < Grid::cell_size * 3 || crate.body.position.y < Grid::cell_size * 3 ||
               crate.body.position.x > Grid::cell_size * (Grid::columns - 3) ||
               crate.body.position.y > Grid::cell_size * (Grid::rows - 3);
    });
}

void Crates::erase_if(const std::function<bool(const Crate &)> &outside) {
    std::erase_if(crates_, outside);
}

void Crates::update(float delta, Player &player, Tracker<Enemy> &enemies, const Grid &grid) {
    for (auto &crate : crates_)
        kinetra::integrate(crate.body, delta, 0.015f);
    std::vector<Enemy *> moving;
    for (auto &enemy : enemies)
        if (enemy.is_active && !enemy.frozen)
            moving.push_back(&enemy);
    std::vector<bool> clear_of_walls(crates_.size());
    bool moved = true;
    const auto touch = [&](kinetra::Body &other, std::size_t crate) {
        auto &body = crates_[crate].body;
        if (kinetra::length(other.position - body.position) > contact_reach)
            return false;
        const auto hit = kinetra::collide(other, body);
        if (hit) {
            kinetra::resolve_contact(other, body, *hit);
            clear_of_walls[crate] = false;
            moved = true;
        }
        return hit.has_value();
    };
    for (int pass = 0; pass < 6 && moved; ++pass) {
        moved = false;
        for (std::size_t i = 0; i < crates_.size(); ++i) {
            auto &body = crates_[i].body;
            touch(player.body, i);
            for (auto *enemy : moving) {
                auto passing = enemy->body;
                touch(enemy->hunter() ? passing : enemy->body, i);
            }
            for (std::size_t j = i + 1; j < crates_.size(); ++j)
                if (touch(body, j))
                    clear_of_walls[i] = false;
            if (clear_of_walls[i])
                continue;
            const auto before = body;
            kinetra::collide_grid(body, grid.collision_view());
            clear_of_walls[i] = same_motion(before, body);
            moved = moved || !clear_of_walls[i];
        }
        const auto before = player.body;
        grid.handle_grid_collision(player);
        moved = moved || !same_motion(before, player.body);
    }
}

std::optional<std::pair<std::size_t, float>> Crates::first_hit(kinetra::Segment segment, float radius,
                                                               bool passes_start) const {
    std::optional<std::pair<std::size_t, float>> nearest;
    for (std::size_t i = 0; i < crates_.size(); ++i) {
        const auto &crate = crates_[i].body;
        const float reach = crate.radius + radius;
        if (passes_start && kinetra::length(segment.start - crate.position) <= reach)
            continue;
        if (const auto hit = kinetra::segment_circle(segment.start, segment.end, crate.position, reach);
            hit && (!nearest || *hit < nearest->second))
            nearest = {{i, *hit}};
    }
    return nearest;
}

void Crates::push(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point) {
    kinetra::apply_body_impulse(crates_[index].body, impulse, point);
}

std::optional<Crates::Broken> Crates::strike(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point) {
    auto &crate = crates_[index];
    if (!crate.gift || ++crate.hits < most_hits) {
        push(index, impulse, point);
        return std::nullopt;
    }
    const Broken broken{crate.body.position, *crate.gift};
    broken_.emplace_back(crate.row, crate.column);
    crates_.erase(crates_.begin() + std::ptrdiff_t(index));
    return broken;
}
}
