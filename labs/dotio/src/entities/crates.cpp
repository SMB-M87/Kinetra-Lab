#include "dotio/entities/crates.h"

#include "dotio/navigation/grid.h"

#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace dotio {
namespace {
constexpr float crate_radius = 24;
constexpr float contact_reach = 60;
static_assert(contact_reach > 2 * crate_radius);

bool same_motion(const kinetra::Body &a, const kinetra::Body &b) {
    return a.position == b.position && a.velocity == b.velocity && a.angle == b.angle &&
           a.angular_velocity == b.angular_velocity;
}
}

void Crates::populate(const Grid &grid, int offset_row, int offset_column) {
    for (int row = 6; row < Grid::rows - 6; ++row)
        for (int col = 6; col < Grid::columns - 6; ++col) {
            const int absolute_row = row + offset_row, absolute_col = col + offset_column;
            if ((absolute_row % 32 + 32) % 32 != 18 || (absolute_col % 32 + 32) % 32 != 18)
                continue;
            if (std::any_of(crates_.begin(), crates_.end(), [&](const Crate &crate) {
                    return crate.row == absolute_row && crate.column == absolute_col;
                }))
                continue;
            if (grid.cell(row, col))
                continue;
            kinetra::Body body;
            body.position = kinetra::grid_cell_center({row, col}, Grid::cell_size, Grid::origin);
            body.mass = 25;
            body.radius = crate_radius;
            body.friction = 0.25f;
            body.restitution = 0.3f;
            crates_.push_back({absolute_row, absolute_col, body});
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
            for (auto *enemy : moving)
                touch(enemy->body, i);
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

std::optional<std::pair<std::size_t, float>> Crates::first_hit(kinetra::Segment segment, float radius) const {
    std::optional<std::pair<std::size_t, float>> nearest;
    for (std::size_t i = 0; i < crates_.size(); ++i)
        if (const auto hit = kinetra::segment_circle(segment.start, segment.end, crates_[i].body.position,
                                                     crates_[i].body.radius + radius);
            hit && (!nearest || *hit < nearest->second))
            nearest = {{i, *hit}};
    return nearest;
}

void Crates::push(std::size_t index, kinetra::Vec2 impulse, kinetra::Vec2 point) {
    kinetra::apply_body_impulse(crates_[index].body, impulse, point);
}
}
