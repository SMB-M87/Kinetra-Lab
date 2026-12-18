#include "dotio/simulation.h"
#include "dotio/ai/fuzzy.h"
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
#include <utility>

namespace dotio {
float Simulation::get_tick_rate() const {
    return tick_rate_;
}

namespace {
/// Second word of the seed sequence of RandomStreams::wander, so that stream differs from the
/// population stream that the same seed starts.
constexpr std::uint32_t wander_stream = 0x57414E44; // "WAND"
/// Second words of the seed sequences of RandomStreams::behavior and RandomStreams::placement.
constexpr std::uint32_t behavior_stream = 0x42485652;  // "BHVR"
constexpr std::uint32_t placement_stream = 0x504C4345; // "PLCE"
constexpr std::uint32_t search_stream = 0x53524348;    // "SRCH"

} // namespace

void RandomStreams::seed(std::uint32_t seed) {
    population.seed(seed);
    std::seed_seq wander_seed{seed, wander_stream};
    wander.seed(wander_seed);
    std::seed_seq behavior_seed{seed, behavior_stream};
    behavior.seed(behavior_seed);
    std::seed_seq placement_seed{seed, placement_stream};
    placement.seed(placement_seed);
    std::seed_seq search_seed{seed, search_stream};
    search.seed(search_seed);
}

void Simulation::initialize(std::uint32_t seed, Difficulty difficulty) {
    balance_ = Balance(difficulty); // Throws before anything else in the world changes.
    passing_.stop(get_enemies(), grid_);
    seed_ = seed;
    spawn_credit_ = 0;
    survival_seconds_ = 0;
    last_round_.reset();
    waiting_ = false;
    start_round();
    random_.seed(seed);
    pursuit_.forget(*this);
    offset_row_ = offset_column_ = 0;
    resident_cells_ = {-1, -1, -1, -1};
    grid_.generate(seed);
    crates_.populate(grid_, offset_row_, offset_column_);

    set_player(dotio::Player(this, {Grid::cell_size * 80.5f, Grid::cell_size * 80.5f}, 0.0f));
    set_ghost(dotio::Player(this, grid_.generate_position(random_.placement), 0.0f));

    for (std::size_t i = 0; i < get_enemies().get_capacity(); i++) {
        const float fear =
            kinetra::uniform_between(random_.behavior, Enemy::spawn_fear_min, Enemy::spawn_fear_max);
        add_enemy(grid_.generate_position(random_.placement), get_player().body.position, fear);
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
    const auto player_cell = kinetra::grid_cell(player_.body.position, Grid::cell_size, Grid::origin);
    const int columns = shift_axis(player_cell.column), rows = shift_axis(player_cell.row);
    if (!columns && !rows)
        return {};
    const kinetra::Vec2 shift{static_cast<float>(columns) * Grid::cell_size,
                              static_cast<float>(rows) * Grid::cell_size};
    offset_column_ += columns;
    offset_row_ += rows;
    // Every route is planned again after the shift, and the lanes would lie elsewhere; the
    // pursuit goals and the search's window too.
    passing_.end(get_enemies(), grid_, false);
    pursuit_.shift(*this);
    grid_.generate(seed_, offset_row_, offset_column_);
    resident_cells_ = {-1, -1, -1, -1};
    player_.body.position -= shift;
    ghost_.body.position -= shift;
    for (auto &enemy : get_enemies()) {
        enemy.body.position -= shift;
        enemy.target -= shift;
        enemy.route.stop();
        if (enemy.body.position.x < Grid::cell_size * 3 || enemy.body.position.y < Grid::cell_size * 3 ||
            enemy.body.position.x > Grid::cell_size * (Grid::columns - 3) ||
            enemy.body.position.y > Grid::cell_size * (Grid::rows - 3)) {
            enemy.is_active = false;
            enemy.route.stop();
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
            enemy.route.stop();
    }
    crates_.erase_if([&](const Crates::Crate &crate) { return outside(crate.body.position, retained_half); });
    // Distance memberships count nearby threats smoothly, independent of player resources.
    // An admission limit prevents new spawns when the near-player spawn area is already busy.
    const auto &settings = difficulty_settings();
    // Survival expands placement, while admission and fuzzy pressure stay local. The dying ticks
    // of a round that is over do not count.
    if (!waiting_)
        survival_seconds_ += elapsed;
    const auto placement_half = spawn_half(normal_half, active_half);
    const auto admission_half = normal_half * 1.75f;
    int nearby_count = 0;
    float nearby_load = 0;
    for (const auto &enemy : get_enemies())
        if (enemy.is_active && !outside(enemy.body.position, retained_half)) {
            nearby_count += !outside(enemy.body.position, admission_half);
            const float distance = kinetra::length(enemy.body.position - player_.body.position);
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
        if (enemy.is_active && outside(enemy.body.position, retained_half)) {
            enemy.is_active = false;
            enemy.route.stop();
            enemy.frozen = true;
            continue;
        }
        if (!enemy.is_active && spawn_due && attempts++ < 8) {
            const auto unit = [&]() { return kinetra::uniform_unit(random_.population); };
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
                                       kinetra::length(other.body.position - spawn) < settings.spawn_spacing;
                            }) ||
                std::any_of(crates_.all().begin(), crates_.all().end(), [&](const Crates::Crate &crate) {
                    return kinetra::length(crate.body.position - spawn) < 50;
                });
            const auto delta = spawn - player_.body.position;
            // Keep the complete body outside 1.1x maximum normal view, at every zoom.
            const auto excluded_half = normal_half * 1.1f;
            const bool offscreen = std::abs(delta.x) - enemy.body.radius > excluded_half.x ||
                                   std::abs(delta.y) - enemy.body.radius > excluded_half.y;
            if (!occupied && !outside(spawn, placement_half) && !outside(spawn, active_half) && offscreen) {
                spawn_due = false;
                enemy.body.position = spawn;
                enemy.target = player_.body.position;
                enemy.body.velocity = {};
                enemy.is_active = true;
                enemy.reset();
            }
        }
        enemy.frozen = outside(enemy.body.position, active_half);
        if (enemy.frozen) {
            enemy.route.stop();
            enemy.body.velocity = {};
        }
    }
}

void Simulation::update_objects(float delta) {
    crates_.update(delta, player_, get_enemies(), grid_);
}

void Simulation::reset_tuning() {
    balance_.reset();
}

void Simulation::start_round() {
    round_kills_ = 0;
    highest_bolt_speed_ = 0;
    round_ticks_ = 0;
    trace_count_ = 0;
    invulnerable_used_ = false;
    balance_changed_ = false;
}

void Simulation::end_round(DeathCause cause, kinetra::Vec2 from) {
    if (waiting_)
        return;
    balance_changed_ = balance_changed_ || balance_.settings != settings_for(balance_.difficulty) ||
                       balance_.tuning != EnemyTuning{};
    RoundEnd end;
    end.numbers = {.difficulty = balance_.difficulty,
                   .seconds_survived = float(survival_seconds_),
                   .kills = round_kills_,
                   .highest_bolt_speed = highest_bolt_speed_};
    end.cause = cause;
    end.from = kinetra::length(from) > 0 ? kinetra::normalized(from) : kinetra::Vec2{};
    // The ring holds the last trace_count_ samples, the newest at (trace_count_ - 1) % size.
    const std::size_t kept = std::min(trace_count_, trace_.size());
    const std::size_t padding = trace_.size() - kept;
    std::fill(end.health_trace.begin(), end.health_trace.begin() + std::ptrdiff_t(padding), 1.f);
    for (std::size_t i = 0; i < kept; ++i)
        end.health_trace[padding + i] = trace_[(trace_count_ - kept + i) % trace_.size()];
    end.health_trace.back() = 0;
    end.invulnerable_used = invulnerable_used_;
    end.balance_changed = balance_changed_;
    last_round_ = end;
    if (after_death_ == AfterDeath::restart) {
        reset();
        return;
    }
    waiting_ = true;
    player_.body.velocity = {};
}

void Simulation::continue_round() {
    if (!waiting_)
        return;
    waiting_ = false;
    reset();
}

void Simulation::finish_tick(bool invulnerable) {
    if (waiting_)
        return;
    invulnerable_used_ = invulnerable_used_ || invulnerable;
    balance_changed_ = balance_changed_ || balance_.settings != settings_for(balance_.difficulty) ||
                       balance_.tuning != EnemyTuning{};
    if (++round_ticks_ % 6 == 0) {
        trace_[trace_count_ % trace_.size()] = std::clamp(player_.health / player_.max_health, 0.f, 1.f);
        ++trace_count_;
    }
}

void Simulation::reset() {
    ++resets_;
    start_round();
    passing_.end(get_enemies(), grid_, false);
    pursuit_.forget(*this);
    spawn_credit_ = 0;
    survival_seconds_ = 0;
    projectiles_.clear();
    get_player().body.velocity = {};
    get_player().cooldown = 0;

    get_player().body.position = grid_.generate_position(random_.placement);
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
        enemy.route.stop();
        enemy.body.velocity = {};
    }
}

void Simulation::set_player(dotio::Player player) {
    player_ = std::move(player);
}

dotio::Player &Simulation::get_player() {
    return player_;
}

void Simulation::set_ghost(dotio::Player ghost) {
    ghost_ = std::move(ghost);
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
    highest_bolt_speed_ = std::max(highest_bolt_speed_, kinetra::length(velocity));
    projectiles_.add_bolt(position, velocity);
}

void Simulation::set_passing(bool passing) {
    passing_.set(passing, get_enemies(), grid_);
}

void Simulation::pass_enemies() {
    passing_.clear_events();
    if (passing_.on())
        passing_.step(get_enemies(), player_, grid_, balance_.tuning, balance_.settings);
}

void Simulation::update_enemies(const float delta, const bool invulnerable) {
    // The passing step before this moves no enemy, so the bolts' sweep starts from the same
    // positions whether it ran or not.
    projectiles_.record_enemies(get_enemies());
    neighbors_.index(get_enemies());
    for (auto &enemy : get_enemies()) {
        if (!enemy.is_active || enemy.frozen)
            continue;
        enemy.target = get_player().body.position;
        enemy.target_velocity = get_player().body.velocity;
        enemy.update(delta);
        enemy.invulnerable = invulnerable;
        grid_.handle_grid_collision(enemy);
        neighbors_.moved(enemy);
    }
}

// Sweep the actual movement segment, resolving only the earliest wall/body hit.
// This prevents vertical shots tunneling and bolts damaging enemies behind walls.
Tracker<Enemy> &Simulation::get_enemies() {
    return enemies_.get_tracker();
}

void Simulation::update_arrows(const float delta, const bool invulnerable) {
    invulnerable_used_ = invulnerable_used_ || (invulnerable && !waiting_);
    if (const auto lethal =
            projectiles_.update_arrows(delta, invulnerable, waiting_, player_, grid_, crates_))
        end_round(DeathCause::arrow, -*lethal);
}

void Simulation::update_bolts(const float delta) {
    round_kills_ += projectiles_.update_bolts(delta, waiting_, get_enemies(), player_, grid_, crates_);
}

Tracker<Arrow> &Simulation::get_arrows() {
    return projectiles_.arrows();
}

Tracker<Bolt> &Simulation::get_bolts() {
    return projectiles_.bolts();
}

} // namespace dotio
