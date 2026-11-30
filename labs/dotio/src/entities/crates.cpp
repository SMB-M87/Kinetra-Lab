#include "dotio/entities/crates.h"

#include "dotio/entities/physics_adapter.h"
#include "dotio/navigation/grid.h"

#include <kinetra/simulation/collision_grid.h>

#include <algorithm>

namespace dotio {
void Crates::populate(const Grid &grid, int offset_row, int offset_column) {
    // One crate in each loaded room; no AI or navigation state belongs to these bodies.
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
            body.radius = 24;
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
    // Iterative contacts let crates transfer momentum and settle against walls.
    for (int pass = 0; pass < 6; ++pass) {
        for (std::size_t i = 0; i < crates_.size(); ++i) {
            auto &body = crates_[i].body;
            auto pushed = dotio::physics_body(player);
            if (const auto hit = kinetra::collide(pushed, body)) {
                kinetra::resolve_contact(pushed, body, *hit);
                dotio::apply_body(player, pushed);
            }
            for (auto &enemy : enemies) {
                if (!enemy.is_active || enemy.frozen || kinetra::length(enemy.position - body.position) > 60)
                    continue;
                auto actor = dotio::physics_body(enemy);
                if (const auto hit = kinetra::collide(actor, body)) {
                    kinetra::resolve_contact(actor, body, *hit);
                    dotio::apply_body(enemy, actor);
                }
            }
            for (std::size_t j = i + 1; j < crates_.size(); ++j)
                if (const auto hit = kinetra::collide(body, crates_[j].body))
                    kinetra::resolve_contact(body, crates_[j].body, *hit);
            kinetra::collide_grid(body, grid.collision_view());
        }
        grid.handle_grid_collision(player);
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
} // namespace dotio
