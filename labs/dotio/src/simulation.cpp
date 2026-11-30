#include "dotio/simulation.h"
#include "dotio/ai/fuzzy.h"
#include "dotio/entities/physics_adapter.h"
#include "dotio/navigation/route.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>

namespace dotio {
float Simulation::get_tick_rate() const {
    return tick_rate_;
}

namespace {
/// Second word of the seed sequence of Simulation::wander_random(), so that stream differs from
/// the population stream that the same world seed starts.
constexpr std::uint32_t wander_stream = 0x57414E44; // "WAND"
/// Second word of the seed sequences of Simulation::behavior_random() and of the placement stream.
constexpr std::uint32_t behavior_stream = 0x42485652;  // "BHVR"
constexpr std::uint32_t placement_stream = 0x504C4345; // "PLCE"

} // namespace

void Simulation::initialize(std::uint32_t seed, Difficulty difficulty) {
    settings_ = settings_for(difficulty); // Throws before anything else in the world changes.
    enemy_tuning_ = {};
    passing_.stop(get_enemies(), grid_);
    difficulty_ = difficulty;
    seed_ = seed;
    spawn_credit_ = 0;
    survival_seconds_ = 0;
    population_random_.seed(seed);
    std::seed_seq wander_seed{seed, wander_stream};
    wander_random_.seed(wander_seed);
    std::seed_seq behavior_seed{seed, behavior_stream};
    behavior_random_.seed(behavior_seed);
    std::seed_seq placement_seed{seed, placement_stream};
    placement_random_.seed(placement_seed);
    offset_row_ = offset_column_ = 0;
    resident_cells_ = {-1, -1, -1, -1};
    grid_.generate(seed);
    crates_.populate(grid_, offset_row_, offset_column_);

    set_player(dotio::Player(this, {Grid::cell_size * 80.5f, Grid::cell_size * 80.5f}, 0.0f));
    set_ghost(dotio::Player(this, grid_.generate_position(placement_random_), 0.0f));

    for (std::size_t i = 0; i < get_enemies().get_capacity(); i++) {
        const float fear =
            kinetra::uniform_between(behavior_random_, Enemy::spawn_fear_min, Enemy::spawn_fear_max);
        add_enemy(grid_.generate_position(placement_random_), get_player().position, fear);
        enemies_[i].initialize();
        // Slots start dormant; player-centered streaming alone chooses spawn density.
        enemies_[i].is_active = false;
        enemies_[i].frozen = true;
    }
}

kinetra::Vec2 Simulation::stream_around_player() {
    const auto shift_axis = [](int cell) {
        return cell < 48 || cell > 106 ? int(std::floor(static_cast<float>(cell - 77) / 16.f)) * 16 : 0;
    };
    const auto player_cell = kinetra::grid_cell(player_.position, Grid::cell_size, Grid::origin);
    const int columns = shift_axis(player_cell.column), rows = shift_axis(player_cell.row);
    if (!columns && !rows)
        return {};
    const kinetra::Vec2 shift{static_cast<float>(columns) * Grid::cell_size,
                              static_cast<float>(rows) * Grid::cell_size};
    offset_column_ += columns;
    offset_row_ += rows;
    // Every route is planned again after the shift, and the lanes would lie elsewhere.
    passing_.end(get_enemies(), grid_, false);
    grid_.generate(seed_, offset_row_, offset_column_);
    resident_cells_ = {-1, -1, -1, -1};
    player_.position -= shift;
    ghost_.position -= shift;
    neighbor_index.clear();
    for (auto &enemy : get_enemies()) {
        enemy.position -= shift;
        enemy.target -= shift;
        enemy.path.clear();
        for (auto &cell : enemy.registered_cells)
            cell = {-1, -1};
        if (enemy.position.x < Grid::cell_size * 3 || enemy.position.y < Grid::cell_size * 3 ||
            enemy.position.x > Grid::cell_size * (Grid::columns - 3) ||
            enemy.position.y > Grid::cell_size * (Grid::rows - 3)) {
            enemy.is_active = false;
            enemy.path.clear();
        }
    }
    projectiles_.shift(shift);
    crates_.shift(shift);
    crates_.populate(grid_, offset_row_, offset_column_);
    return shift;
}

void Simulation::stream_enemies(kinetra::Vec2 center, kinetra::Vec2 normal_half, kinetra::Vec2 active_half,
                                kinetra::Vec2 retained_half, float elapsed) {
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Spawn elapsed time must be finite and nonnegative");
    const auto outside = [&](kinetra::Vec2 position, kinetra::Vec2 half) {
        return std::abs(position.x - center.x) > half.x || std::abs(position.y - center.y) > half.y;
    };
    // Trim residency at cell boundaries, independently of camera pan/zoom.
    const auto first = kinetra::grid_cell(center - retained_half, Grid::cell_size, Grid::origin);
    const auto last = kinetra::grid_cell(center + retained_half, Grid::cell_size, Grid::origin);
    const std::array<int, 4> region{
        std::clamp(first.row, 0, Grid::rows - 1), std::clamp(first.column, 0, Grid::columns - 1),
        std::clamp(last.row, 0, Grid::rows - 1), std::clamp(last.column, 0, Grid::columns - 1)};
    if (region != resident_cells_) {
        // Only the entering and leaving strips change occupancy; set_cell() keeps the route
        // planner in step, and routes planned on the old cells are dropped.
        const auto inside = [](int row, int column, const std::array<int, 4> &bounds) {
            return row >= bounds[0] && column >= bounds[1] && row <= bounds[2] && column <= bounds[3];
        };
        for (int row = 0; row < Grid::rows; ++row)
            for (int col = 0; col < Grid::columns; ++col) {
                const bool admitted = inside(row, col, region);
                if (resident_cells_[0] >= 0 && admitted == inside(row, col, resident_cells_))
                    continue;
                const int cell = admitted ? terrain_cell(row, col) : 1;
                if (cell != grid_.cell(row, col))
                    grid_.set_cell(row, col, cell);
            }
        resident_cells_ = region;
        for (auto &enemy : get_enemies())
            enemy.path.clear();
    }
    crates_.erase_if([&](const Crates::Crate &crate) { return outside(crate.body.position, retained_half); });
    // Distance memberships count nearby threats smoothly, independent of player resources.
    // An admission limit prevents new spawns when the near-player spawn area is already busy.
    const auto &settings = difficulty_settings();
    // Survival expands placement, while admission and fuzzy pressure stay local.
    survival_seconds_ += elapsed;
    const auto placement_half = spawn_half(normal_half, active_half);
    const auto admission_half = normal_half * 1.75f;
    int nearby_count = 0;
    float nearby_load = 0;
    for (const auto &enemy : get_enemies())
        if (enemy.is_active && !outside(enemy.position, retained_half)) {
            nearby_count += !outside(enemy.position, admission_half);
            const float distance = kinetra::length(enemy.position - player_.position);
            nearby_load += std::clamp((1200 - distance) / 700, 0.f, 1.f);
        }
    const float spawn_rate =
        nearby_count < settings.active_spawn_limit
            ? Fuzzy::spawn_rate(nearby_load * settings.crowd_load_multiplier) * settings.spawn_rate_multiplier
            : 0;
    spawn_credit_ = spawn_rate > 0 ? std::min(1.f, spawn_credit_ + elapsed * spawn_rate) : 0;
    bool spawn_due = elapsed > 0 && spawn_credit_ >= 1;
    if (spawn_due)
        spawn_credit_ = 0; // No catch-up burst after pauses, blocked attempts or crowded periods.
    int attempts = 0;
    for (auto &enemy : get_enemies()) {
        if (enemy.is_active && outside(enemy.position, retained_half)) {
            for (auto cell : enemy.registered_cells)
                if (auto found = neighbor_index.find(cell); found != neighbor_index.end())
                    found->second.erase(&enemy);
            enemy.is_active = false;
            enemy.path.clear();
            enemy.frozen = true;
            continue;
        }
        if (!enemy.is_active && spawn_due && attempts++ < 8) {
            const auto unit = [&]() { return kinetra::uniform_unit(population_random_); };
            const kinetra::Vec2 position{center.x + (unit() * 2 - 1) * placement_half.x,
                                         center.y + (unit() * 2 - 1) * placement_half.y};
            const auto cell = kinetra::grid_cell(position, Grid::cell_size, Grid::origin);
            if (!kinetra::contains(grid_.collision_view(), cell) || grid_.cell(cell.row, cell.column))
                continue;
            const kinetra::Vec2 spawn = kinetra::grid_cell_center(cell, Grid::cell_size, Grid::origin);
            const bool occupied =
                std::any_of(get_enemies().get_instances(),
                            get_enemies().get_instances() + get_enemies().get_capacity(),
                            [&](const Enemy &other) {
                                return other.is_active &&
                                       kinetra::length(other.position - spawn) < settings.spawn_spacing;
                            }) ||
                std::any_of(crates_.all().begin(), crates_.all().end(), [&](const Crates::Crate &crate) {
                    return kinetra::length(crate.body.position - spawn) < 50;
                });
            const auto delta = spawn - player_.position;
            // Keep the complete body outside 1.1x maximum normal view, at every zoom.
            const auto excluded_half = normal_half * 1.1f;
            const bool offscreen = std::abs(delta.x) - enemy.radius > excluded_half.x ||
                                   std::abs(delta.y) - enemy.radius > excluded_half.y;
            if (!occupied && !outside(spawn, placement_half) && !outside(spawn, active_half) && offscreen) {
                spawn_due = false;
                enemy.position = spawn;
                enemy.target = player_.position;
                enemy.velocity = {};
                enemy.is_active = true;
                enemy.reset();
                for (auto &registered : enemy.registered_cells) {
                    if (auto found = neighbor_index.find(registered); found != neighbor_index.end())
                        found->second.erase(&enemy);
                    registered = {-1, -1};
                }
            }
        }
        enemy.frozen = outside(enemy.position, active_half);
        if (enemy.frozen) {
            enemy.path.clear();
            enemy.velocity = {};
        }
    }
}

void Simulation::update_objects(float delta) {
    crates_.update(delta, player_, get_enemies(), grid_);
}

void Simulation::reset_tuning() {
    settings_ = settings_for(difficulty_);
    enemy_tuning_ = {};
}

void Simulation::reset() {
    ++resets_;
    passing_.end(get_enemies(), grid_, false);
    spawn_credit_ = 0;
    survival_seconds_ = 0;
    neighbor_index.clear();
    projectiles_.clear();
    get_player().velocity = {};
    get_player().cooldown = 0;

    get_player().position = grid_.generate_position(placement_random_);
    get_player().health = get_player().max_health;
    get_player().mana = get_player().max_mana;
    get_player().kills = 1;
    // Restart through the same offscreen population controller; resetting the
    // whole fixed pool must not materialize hundreds of enemies near the player.
    for (auto &enemy : get_enemies()) {
        if (enemy.is_active)
            enemy.reset();
        enemy.is_active = false;
        enemy.frozen = true;
        enemy.path.clear();
        enemy.velocity = {};
        for (auto &cell : enemy.registered_cells)
            cell = {-1, -1};
    }
}

void Simulation::set_player(dotio::Player player) {
    player_ = player;
}

dotio::Player &Simulation::get_player() {
    return player_;
}

void Simulation::set_ghost(dotio::Player ghost) {
    ghost_ = ghost;
}

dotio::Player &Simulation::get_ghost() {
    return ghost_;
}

void Simulation::add_enemy(const kinetra::Vec2 position, kinetra::Vec2 target, const float fear) {
    enemies_ += Enemy(this, position, target, 0.0f, fear);
}

void Simulation::add_arrow(const kinetra::Vec2 position, const kinetra::Vec2 velocity) {
    projectiles_.add_arrow(position, velocity);
}

void Simulation::add_bolt(const kinetra::Vec2 position, const kinetra::Vec2 velocity) {
    projectiles_.add_bolt(position, velocity);
}

void Simulation::set_passing(bool passing) {
    passing_.set(passing, get_enemies(), grid_);
}

void Simulation::update_enemies(const float delta, const bool invulnerable) {
    passing_.clear_events();
    projectiles_.record_enemies(get_enemies());
    if (passing_.on())
        passing_.step(get_enemies(), player_, grid_, enemy_tuning_, settings_);
    for (auto &enemy : get_enemies()) {
        if (!enemy.is_active || enemy.frozen)
            continue;
        enemy.target = get_player().position;
        enemy.target_velocity = get_player().velocity;
        enemy.update(delta);
        enemy.invulnerable = invulnerable;
        grid_.handle_grid_collision(enemy);
    }
}

// Sweep the actual movement segment, resolving only the earliest wall/body hit.
// This prevents vertical shots tunneling and bolts damaging enemies behind walls.
void Simulation::draw(dotio::Renderer &renderer, const std::function<void(Enemy &)> &after_enemy) {
    for (auto &enemy : get_enemies()) {
        if (!enemy.is_active)
            continue;
        enemy.draw(renderer);
        if (after_enemy)
            after_enemy(enemy);
    }

    for (auto &arrow : get_arrows()) {
        if (!arrow.is_active)
            continue;
        arrow.draw(renderer);
    }

    for (auto &bolt : get_bolts()) {
        if (!bolt.is_active)
            continue;
        bolt.draw(renderer);
    }

    get_player().draw(renderer);
}

Tracker<Enemy> &Simulation::get_enemies() {
    return enemies_.get_tracker();
}

void Simulation::update_arrows(const float delta, const bool invulnerable) {
    if (projectiles_.update_arrows(delta, invulnerable, player_, grid_, crates_))
        reset();
}

void Simulation::update_bolts(const float delta) {
    projectiles_.update_bolts(delta, get_enemies(), player_, grid_, crates_);
}

Tracker<Arrow> &Simulation::get_arrows() {
    return projectiles_.arrows();
}

Tracker<Bolt> &Simulation::get_bolts() {
    return projectiles_.bolts();
}

} // namespace dotio
