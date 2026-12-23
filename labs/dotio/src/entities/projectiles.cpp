#include "dotio/entities/projectiles.h"

#include "dotio/entities/ally.h"
#include "dotio/moments.h"
#include "dotio/navigation/grid.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>

namespace dotio {
void Projectiles::add_arrow(kinetra::Vec2 position, kinetra::Vec2 velocity) {
    arrows_ += Arrow(position, velocity);
}

void Projectiles::add_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity) {
    bolts_ += Bolt(position, velocity);
}

void Projectiles::add_ally_bolt(kinetra::Vec2 position, kinetra::Vec2 velocity) {
    ally_bolts_ += Bolt(position, velocity);
}

void Projectiles::record_enemies(Tracker<Enemy> &enemies) {
    enemies_moved_ = true;
    std::size_t index = 0;
    for (const auto &enemy : enemies)
        previous_enemy_positions_[index++] = enemy.body.position;
}

void Projectiles::shift(kinetra::Vec2 shift) {
    for (auto &arrow : arrows())
        arrow.body.position -= shift;
    for (auto &bolt : bolts())
        bolt.body.position -= shift;
    for (auto &bolt : ally_bolts())
        bolt.body.position -= shift;
    enemies_moved_ = false;
}

void Projectiles::clear() {
    enemies_moved_ = false;
    for (auto &arrow : arrows())
        arrow.is_active = false;
    for (auto &bolt : bolts())
        bolt.is_active = false;
    for (auto &bolt : ally_bolts())
        bolt.is_active = false;
}

std::optional<kinetra::Vec2> Projectiles::update_arrows(const float delta, const bool invulnerable,
                                                        const bool inert, Player &player, Ally &ally,
                                                        const Grid &grid, Crates &crates, Moments &moments) {
    for (auto &arrow : arrows()) {
        if (!arrow.is_active)
            continue;
        const kinetra::Segment segment{arrow.body.position,
                                       arrow.body.position + arrow.body.velocity * delta};
        kinetra::Vec2 wall{}, hit{};
        const bool blocked = grid.is_intersecting_any_cell(segment, wall);
        const bool hits_player =
            Grid::segment_circle_intersection(segment, player.body.position, player.body.radius, hit) & 1;
        const auto object = crates.first_hit(segment, 0);
        constexpr float never = std::numeric_limits<float>::infinity();
        const float object_distance =
            object ? object->second * kinetra::length(segment.end - segment.start) : never;
        const auto ally_fraction =
            ally.standing()
                ? kinetra::segment_circle(segment.start, segment.end, ally.body.position, ally.body.radius)
                : std::nullopt;
        const float ally_distance =
            ally_fraction ? *ally_fraction * kinetra::length(segment.end - segment.start) : never;
        if (ally_distance <
            std::min({object_distance, blocked ? kinetra::length(wall - segment.start) : never,
                      hits_player ? kinetra::length(hit - segment.start) : never})) {
            arrow.is_active = false;
            if (!inert)
                ally.hit();
            continue;
        }
        if (object && (!blocked || object_distance < kinetra::length(wall - segment.start)) &&
            (!hits_player || object_distance < kinetra::length(hit - segment.start))) {
            const auto point = segment.start + (segment.end - segment.start) * object->second;
            crates.push(object->first, arrow.body.velocity * 0.2f, point);
            arrow.is_active = false;
        } else if (hits_player && (!blocked || kinetra::length(hit - segment.start) <
                                                   kinetra::length(wall - segment.start))) {
            arrow.is_active = false;
            if (inert)
                continue;
            if (!invulnerable)
                player.health -= 10;
            if (player.health <= 0)
                return arrow.body.velocity;
            if (!invulnerable)
                moments.add({.kind = MomentKind::player_hit, .at = player.body.position});
        } else if (blocked) {
            arrow.is_active = false;
        } else {
            arrow.update(delta);
        }
    }
    return std::nullopt;
}

BoltHits Projectiles::update_bolts(const float delta, const bool inert, Tracker<Enemy> &enemies,
                                   Player &player, const Grid &grid, Crates &crates, Moments &moments) {
    BoltHits hits;
    const auto fly = [&](Bolt &bolt, const bool own) {
        if (!bolt.is_active)
            return;
        const kinetra::Segment segment{bolt.body.position, bolt.body.position + bolt.body.velocity * delta};
        kinetra::Vec2 wall{};
        const bool blocked = grid.is_intersecting_any_cell(segment, wall);
        float nearest =
            blocked ? kinetra::length(wall - segment.start) : std::numeric_limits<float>::infinity();
        Enemy *victim = nullptr;
        std::size_t index = 0;
        for (auto &enemy : enemies) {
            const auto previous = enemies_moved_ ? previous_enemy_positions_[index] : enemy.body.position;
            ++index;
            const kinetra::Segment relative{segment.start, segment.end - (enemy.body.position - previous)};
            if (!enemy.is_active)
                continue;
            const auto fraction = kinetra::segment_circle(relative.start, relative.end, previous,
                                                          enemy.body.radius + Bolt::radius);
            if (!fraction)
                continue;
            const float distance = *fraction * kinetra::length(segment.end - segment.start);
            if (distance < nearest) {
                nearest = distance;
                victim = &enemy;
            }
        }
        const auto object = crates.first_hit(segment, Bolt::radius, !own);
        if (object && object->second * kinetra::length(segment.end - segment.start) < nearest) {
            const auto point = segment.start + (segment.end - segment.start) * object->second;
            const auto impulse = bolt.body.velocity * 0.5f;
            bolt.is_active = false;
            if (inert || !own)
                crates.push(object->first, impulse, point);
            else if (const auto broken = crates.strike(object->first, impulse, point))
                hits.broken.push_back(*broken);
        } else if (victim) {
            bolt.is_active = false;
            if (--victim->hits_remaining > 0) {
                if (!inert)
                    moments.add(moment_of(MomentKind::enemy_hit, *victim, enemies));
                return;
            }
            victim->is_active = false;
            if (inert)
                return;
            moments.add(moment_of(MomentKind::kill, *victim, enemies));
            hits.fallen.push_back({victim->body.position, victim->elite(), victim->is<Hunt>()});
            player.kills = std::min(int(player.max_bullet_kills) + 1, player.kills + 1);
            if (!own)
                return;
            const float health = victim->is<Recover>() ? 40.f : victim->is<Kamikaze>() ? 20.f : 10.f;
            player.health = std::min(player.max_health, player.health + health);
            if (victim->is<Recover>() || victim->is<Kamikaze>())
                player.mana = std::min(player.max_mana, player.mana + health);
        } else if (blocked) {
            bolt.is_active = false;
        } else {
            bolt.update(delta);
        }
    };
    for (auto &bolt : bolts())
        fly(bolt, true);
    for (auto &bolt : ally_bolts())
        fly(bolt, false);
    enemies_moved_ = false;
    return hits;
}
}
