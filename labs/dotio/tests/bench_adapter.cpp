#include "dotio/testing/bench_adapter.h"
#include "dotio/application.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/testing/path_measure.h"
#include "kinetra_lab/testing/path_smoothing_names.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/weighted_grid.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>

namespace dotio::testing {
namespace {
// --- Access to the world. The only part that follows changes of Dotio's interface. -----

constexpr int rows = Grid::rows, columns = Grid::columns;
constexpr float cell = 100; // Legacy pixels per grid cell.

bool wall(Application &application, int row, int column) {
    return application.simulation().grid().cell(row, column) != 0;
}

bool sight_blocked(Application &application, kinetra::Vec2 from, kinetra::Vec2 to) {
    kinetra::Vec2 hit{};
    return application.simulation().grid().is_intersecting_any_cell({from, to}, hit);
}

bool route_empty(const Enemy &enemy) {
    return !enemy.route.following();
}

// --- Scripted player. -----------------------------------------------------------------

/// Ticks per simulated second; Dotio's fixed update rate.
constexpr int ticks_per_second = static_cast<int>(Application::real_time_ups);
/// Distance at which the player counts a waypoint as reached, in legacy pixels.
constexpr float waypoint_reach = 35;
/// Ticks without getting closer to the next waypoint before the player picks a new walk.
constexpr int player_patience_ticks = 90;
/// Farthest enemy the player shoots at, in legacy pixels: about the normal view.
constexpr float shooting_range = 900;

/// Walks to random free cells 6 to 16 cells away and shoots at the nearest enemy in sight.
/// Deterministic for a seed: its own generator, and the world's state. It only reads the world
/// and answers with ordinary commands, and plans its walks with kinetra::WeightedGrid, so it
/// does not depend on the enemy route planning it measures.
class Player {
  public:
    explicit Player(std::uint32_t seed) : random_(seed ^ 0x504C4159u) {}

    Commands commands(Application &application) {
        auto &world = application.simulation();
        const auto position = world.get_player().body.position;
        const auto offset = world.world_offset();
        if (offset != offset_ || world.reset_count() != resets_) {
            route_.clear(); // The window moved or the player respawned: the route is stale.
            offset_ = offset;
            resets_ = world.reset_count();
        }
        if (next_ >= route_.size() || ++waiting_ > player_patience_ticks)
            plan(application, position);
        Commands commands;
        if (next_ < route_.size()) {
            auto to = route_[next_] - position;
            const float distance = kinetra::length(to);
            if (distance < best_) {
                best_ = distance;
                waiting_ = 0;
            }
            if (distance < waypoint_reach) {
                ++next_;
                best_ = std::numeric_limits<float>::infinity();
            } else {
                to = to / distance;
                commands.direction = {to.x, -to.y};
            }
        }
        if (const auto *target = nearest_visible_enemy(application, position)) {
            commands.aim = to_world(target->body.position);
            commands.shoot = true;
        }
        return commands;
    }

  private:
    void plan(Application &application, kinetra::Vec2 position) {
        route_.clear();
        next_ = 0;
        waiting_ = 0;
        best_ = std::numeric_limits<float>::infinity();
        kinetra::WeightedGrid grid({columns * cell, rows * cell}, {cell, cell});
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column)
                grid.block(row * columns + column, wall(application, row, column));
        const int row = int(position.y / cell), column = int(position.x / cell);
        for (int attempt = 0; attempt < 40 && route_.empty(); ++attempt) {
            const int distance = 6 + int(random_() % 11);
            const float angle = float(random_() % 3600) * 0.1f * 3.14159265f / 180.f;
            // Kinetra's cos and sin round alike on every C library, so a seed walks to the same
            // goal cells, and plays the same game, on Linux and on Windows.
            const kinetra::Vec2 direction = kinetra::unit_vector(angle);
            const int goal_row = row + int(std::lround(direction.y * float(distance)));
            const int goal_column = column + int(std::lround(direction.x * float(distance)));
            if (goal_row < 1 || goal_column < 1 || goal_row >= rows - 1 || goal_column >= columns - 1 ||
                wall(application, goal_row, goal_column))
                continue;
            for (const auto point :
                 grid.path(position, {(float(goal_column) + 0.5f) * cell, (float(goal_row) + 0.5f) * cell}))
                route_.push_back(point);
        }
    }

    const Enemy *nearest_visible_enemy(Application &application, kinetra::Vec2 position) {
        const Enemy *nearest = nullptr;
        float nearest_distance = shooting_range;
        for (const auto &enemy : application.simulation().get_enemies()) {
            if (!enemy.is_active || enemy.frozen)
                continue;
            const float distance = kinetra::length(enemy.body.position - position);
            if (distance < nearest_distance && !sight_blocked(application, position, enemy.body.position)) {
                nearest = &enemy;
                nearest_distance = distance;
            }
        }
        return nearest;
    }

    std::mt19937 random_;
    std::vector<kinetra::Vec2> route_;
    std::size_t next_{};
    int waiting_{};
    float best_{std::numeric_limits<float>::infinity()};
    kinetra::Vec2 offset_{};
    std::uint64_t resets_{};
};

// --- Observation. ---------------------------------------------------------------------

using State = AiState;

/// Ticks a moving enemy may stay within stuck_radius of one point before it counts as stuck.
constexpr std::uint64_t stuck_ticks = std::uint64_t{2} * ticks_per_second;
/// Distance an enemy must leave its anchor point by to count as moving, in legacy pixels.
constexpr float stuck_radius = 25;
/// Depth an enemy's body may reach into a wall cell before the tick counts as an overlap, in
/// legacy pixels. Contact pushes a body out after each move, so a small depth is normal.
constexpr float overlap_tolerance = 2;
/// Distance between an enemy that left and the player within which it left by touching the
/// player, beyond two enemy radii, in legacy pixels.
constexpr float contact_margin = 12;
/// Most ticks a run takes.
constexpr std::uint64_t most_ticks = 100000000;

/// What the observer remembers about one enemy slot between two ticks.
struct Slot {
    bool active{};
    State state{State::wander};
    kinetra::Vec2 position{}, anchor{};
    std::uint64_t anchor_tick{}, pursuit_start{};
    bool stuck{};
    /// The velocity after the last update, and, for the path length per leg (#247), where the
    /// current pursuit began and the distance travelled since, in legacy pixels.
    kinetra::Vec2 velocity{}, pursuit_origin{};
    double pursuit_travelled{};
    /// Whether the enemy followed a route after the last update (#247).
    bool on_route{};
};

/// Deepest overlap of `enemy`'s body with a wall cell, in legacy pixels; zero when clear.
float wall_overlap(Application &application, const Enemy &enemy) {
    float deepest = 0;
    const int row = int(enemy.body.position.y / cell), column = int(enemy.body.position.x / cell);
    for (int y = std::max(0, row - 1); y <= std::min(rows - 1, row + 1); ++y)
        for (int x = std::max(0, column - 1); x <= std::min(columns - 1, column + 1); ++x) {
            if (!wall(application, y, x))
                continue;
            const float nearest_x = std::clamp(enemy.body.position.x, float(x) * cell, float(x + 1) * cell);
            const float nearest_y = std::clamp(enemy.body.position.y, float(y) * cell, float(y + 1) * cell);
            const float distance =
                std::hypot(enemy.body.position.x - nearest_x, enemy.body.position.y - nearest_y);
            deepest = std::max(deepest, enemy.body.radius - distance);
        }
    return deepest;
}

/// Mixes `value`, rounded to a sixteenth of a legacy pixel, into an FNV-1a style `hash`.
void mix(std::uint64_t &hash, float value) {
    hash = (hash ^ std::uint64_t(std::int64_t(std::lround(double(value) * 16)))) * 1099511628211ull;
}

/// Counts what the enemies of one game do, tick by tick, from what the world shows before and
/// after each update; with an event stream, writes a line per counted event.
class Observer {
  public:
    Observer(Simulation &world, std::ostream *events)
        : world_(world), events_(events), slots_(world.get_enemies().get_capacity()),
          arrows_(world.get_arrows().get_capacity()) {
        if (events_)
            *events_ << "tick,slot,event,detail\n";
    }

    /// Remembers what an update changes: the player's health, kills, respawns and position, and
    /// the window's offset.
    void before() {
        health_ = world_.get_player().health;
        kills_ = world_.get_player().kills;
        resets_ = world_.reset_count();
        offset_ = world_.world_offset();
        player_ = world_.get_player().body.position;
    }

    /// Counts tick `tick` after its update.
    void after(Application &application, std::uint64_t tick, BehaviorRun &run) {
        const bool reset = world_.reset_count() != resets_;
        const auto shift = world_.world_offset() - offset_;
        const auto &self = world_.get_player();
        run.ticks += 1;
        if (reset) {
            ++run.deaths;
            event(tick, -1, "death", "");
        } else {
            run.damage += std::max(0.f, health_ - self.health);
            run.kills += std::uint64_t(std::max(0, self.kills - kills_));
        }
        std::size_t index = 0;
        for (const auto &arrow : world_.get_arrows()) {
            run.arrows += arrow.is_active && !arrows_[index];
            arrows_[index++] = arrow.is_active;
        }
        index = 0;
        for (auto &enemy : world_.get_enemies()) {
            auto &slot = slots_[index];
            slot.position -= shift;
            slot.anchor -= shift;
            slot.pursuit_origin -= shift;
            observe(application, enemy, slot, int(index), tick, reset, shift, run);
            ++index;
        }
        if (tick % ticks_per_second == 0) {
            mix(run.fingerprint, self.body.position.x);
            mix(run.fingerprint, self.body.position.y);
        }
    }

    /// Writes the path columns of the whole run (#247) into `run`, after its last update.
    void finish(BehaviorRun &run) const {
        run.turning_per_cell = paths_.turning_per_length();
        run.peak_curvature = paths_.peak_curvature();
        run.path_length_ratio = paths_.path_length_ratio();
        run.measured_legs = paths_.legs();
        run.smoothing_fallbacks = world_.smoothing_fallbacks();
    }

  private:
    void event(std::uint64_t tick, int slot, const char *what, const std::string &detail) {
        if (!events_)
            return;
        *events_ << tick << ',';
        if (slot >= 0)
            *events_ << slot;
        *events_ << ',' << what << ',' << detail << '\n';
    }

    /// Counts what enemy slot `index` did in tick `tick`.
    void observe(Application &application, const Enemy &enemy, Slot &slot, int index, std::uint64_t tick,
                 bool reset, kinetra::Vec2 shift, BehaviorRun &run) {
        if (!enemy.is_active) {
            if (slot.active && !reset)
                left(enemy, slot, index, tick, shift, run);
            slot.active = false;
            return;
        }
        const State state = state_of(enemy);
        if (!slot.active) {
            ++run.spawns;
            slot = {true, state, enemy.body.position, enemy.body.position, tick,
                    0,    false, enemy.body.velocity};
            event(tick, index, "spawn", name(state));
            return;
        }
        ++run.resident_ticks;
        if (enemy.frozen) {
            slot.state = state;
            slot.position = slot.anchor = enemy.body.position;
            slot.anchor_tick = tick;
            slot.velocity = enemy.body.velocity;
            return;
        }
        ++run.enemy_ticks;
        ++run.state_ticks[static_cast<std::size_t>(state)];
        // The path's shape in grid cells, above a tenth of the top speed: the speed at which
        // the fastest state's push settles under friction (#247).
        const auto moved = enemy.body.position - slot.position;
        // How a path looks is measured where an enemy follows a route (as Demo's, settled with
        // the user on 2026-12-04, #247).
        if (slot.on_route)
            paths_.tick(slot.velocity, enemy.body.velocity, moved / cell,
                        0.1f * enemy.settling_speed(top_push()));
        if (slot.state == State::pursue)
            slot.pursuit_travelled += double(kinetra::length(moved));
        if (state != slot.state)
            transition(enemy, slot, state, index, tick, run);
        const bool follows_route = state == State::pursue || state == State::recover ||
                                   (state == State::kamikaze && !enemy.line_of_sight);
        if (follows_route) {
            ++run.following_ticks;
            run.routeless_ticks += route_empty(enemy);
        }
        if (state == State::attack) {
            run.attack_distance += kinetra::length(enemy.body.position - world_.get_player().body.position);
            ++run.attack_distance_ticks;
        }
        if (kinetra::length(enemy.body.position - slot.anchor) > stuck_radius) {
            slot.anchor = enemy.body.position;
            slot.anchor_tick = tick;
            slot.stuck = false;
        } else if (state != State::attack && !slot.stuck && tick - slot.anchor_tick >= stuck_ticks) {
            slot.stuck = true;
            ++run.stuck;
            event(tick, index, "stuck", name(state));
        }
        run.overlap_ticks += wall_overlap(application, enemy) > overlap_tolerance;
        slot.state = state;
        slot.position = enemy.body.position;
        slot.velocity = enemy.body.velocity;
        slot.on_route = enemy.route.following();
        if (tick % ticks_per_second == 0) {
            mix(run.fingerprint, enemy.body.position.x);
            mix(run.fingerprint, enemy.body.position.y);
        }
    }

    /// Counts how an active enemy left: touching the player, killed by it, or otherwise.
    void left(const Enemy &enemy, const Slot &slot, int index, std::uint64_t tick, kinetra::Vec2 shift,
              BehaviorRun &run) {
        const float gap = kinetra::length(slot.position - (player_ - shift));
        if (gap < 2 * enemy.body.radius + contact_margin) {
            ++run.contacts;
            run.kamikaze_contacts += slot.state == State::kamikaze;
            event(tick, index, "contact", name(slot.state));
        } else if (world_.get_player().kills > kills_) {
            // Counted in kills by after().
            event(tick, index, "killed", name(slot.state));
        } else {
            ++run.retired;
            event(tick, index, "retired", name(slot.state));
        }
    }

    /// Counts an enemy's change from its slot's state to `state`.
    void transition(const Enemy &enemy, Slot &slot, State state, int index, std::uint64_t tick,
                    BehaviorRun &run) {
        run.sightings += slot.state == State::wander && state == State::attack;
        if (slot.state == State::pursue) {
            run.pursuit_found += state == State::attack;
            run.pursuit_gave_up += state == State::wander;
            run.pursuit_ticks += tick - slot.pursuit_start;
            // A pursuit that found the player or gave up at the end of its route is a
            // completed leg, from where it began to where it ended.
            if (state == State::attack || state == State::wander)
                paths_.leg(slot.pursuit_travelled / cell,
                           double(kinetra::length(enemy.body.position - slot.pursuit_origin)) / cell);
        }
        if (state == State::pursue) {
            ++run.pursuits;
            slot.pursuit_start = tick;
            slot.pursuit_origin = enemy.body.position;
            slot.pursuit_travelled = 0;
        }
        run.recoveries += state == State::recover;
        run.recover_to_pursue += slot.state == State::recover && state == State::pursue;
        run.recover_to_kamikaze += slot.state == State::recover && state == State::kamikaze;
        run.kamikazes += state == State::kamikaze;
        slot.anchor = enemy.body.position;
        slot.anchor_tick = tick;
        slot.stuck = false;
        event(tick, index, "state", std::string(name(slot.state)) + '>' + name(state));
    }

    /// The largest push of any state in an update, in legacy pixels per update: the strongest
    /// state force times the difficulty's movement multiplier.
    float top_push() {
        const auto &tuning = world_.enemy_tuning();
        return std::max({tuning.wander_force, tuning.attack_force, tuning.pursue_force, tuning.recover_force,
                         tuning.kamikaze_force}) *
               world_.difficulty_settings().movement_multiplier;
    }

    Simulation &world_;
    std::ostream *events_;
    /// The path shape of every enemy, in grid cells (#247).
    kinetra_lab::testing::PathMeasure paths_;
    std::vector<Slot> slots_;
    std::vector<bool> arrows_;
    float health_{};
    int kills_{};
    std::uint64_t resets_{};
    kinetra::Vec2 offset_{}, player_{};
};

/// The difficulty a scenario names.
Difficulty difficulty_of(const std::string &name) {
    if (name == "easy")
        return Difficulty::easy;
    if (name == "medium")
        return Difficulty::medium;
    if (name == "hard")
        return Difficulty::hard;
    throw std::runtime_error("Unknown difficulty " + name + "; Dotio knows easy, medium and hard");
}

/// A variant's settings from its JSON object.
BenchVariant parse_variant(const std::string &name, const std::string &text) {
    const std::string where = "variants." + name;
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object())
        throw std::runtime_error(where + " must be a JSON object");
    BenchVariant variant{.name = name, .paths = {}, .forces = {}};
    for (const auto &[key, value] : json.items()) {
        if (key == "wander") {
            if (!value.is_string() || (value != "steering" && value != "path"))
                throw std::runtime_error(where + ".wander must be \"steering\" or \"path\"");
            variant.wander = value == "path" ? WanderMode::path : WanderMode::steering;
        } else if (key == "paths") {
            // Each step of #247's plan adds its switch here, off by default, as in Demo.
            if (!value.is_object())
                throw std::runtime_error(where + ".paths must be a JSON object");
            for (const auto &[switch_name, setting] : value.items()) {
                if (switch_name == "pathSmoothing") {
                    const auto method =
                        setting.is_string()
                            ? kinetra_lab::testing::path_smoothing_of(setting.get<std::string>())
                            : std::nullopt;
                    if (!method)
                        throw std::runtime_error(where + ".paths.pathSmoothing must be one of " +
                                                 std::string(kinetra_lab::testing::known_path_smoothing));
                    variant.paths.smoothing = *method;
                } else if (switch_name == "pathFollowing") {
                    if (!setting.is_string() || (setting != "visible" && setting != "pursuit"))
                        throw std::runtime_error(where +
                                                 R"(.paths.pathFollowing must be "visible" or "pursuit")");
                    variant.paths.pursuit = setting == "pursuit";
                } else {
                    throw std::runtime_error("Unknown property in " + where + ".paths: " + switch_name);
                }
            }
        } else if (key == "forces") {
            // The state forces, the parameters kinetra_bench tune searches (#248, step 7).
            if (!value.is_object())
                throw std::runtime_error(where + ".forces must be a JSON object");
            for (const auto &[state, force] : value.items()) {
                float *field = state == "wander"     ? &variant.forces.wander_force
                               : state == "attack"   ? &variant.forces.attack_force
                               : state == "pursue"   ? &variant.forces.pursue_force
                               : state == "recover"  ? &variant.forces.recover_force
                               : state == "kamikaze" ? &variant.forces.kamikaze_force
                                                     : nullptr;
                if (field == nullptr)
                    throw std::runtime_error("Unknown property in " + where + ".forces: " + state);
                if (!force.is_number() || !(force.get<double>() >= 0) ||
                    force.get<double>() > double(max_state_force))
                    throw std::runtime_error(where + ".forces." + state + " must be a number from 0 to " +
                                             std::to_string(int(max_state_force)));
                *field = force.get<float>();
            }
        } else {
            throw std::runtime_error("Unknown property in " + where + ": " + key);
        }
    }
    return variant;
}

void write_file(const std::filesystem::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    if (!out)
        throw std::runtime_error("Cannot write " + path.string());
}

double ratio(double part, double whole) {
    return whole > 0 ? part / whole : 0;
}

/// One statistic of the behavior benchmark's table: its label, its printf format and how it
/// follows from a variant's runs on one difficulty.
struct Statistic {
    std::string label;
    /// Its column in statistics.csv.
    const char *column;
    const char *format;
    double (*value)(const BehaviorRun &);
};

/// Simulated ticks per minute, and per enemy-minute: one simulated enemy for 60 s.
constexpr double ticks_per_minute = 60.0 * ticks_per_second;

/// The statistics in the behavior benchmark's order; rates per minute of simulated time, or
/// per enemy-minute. The times come last, so that what a machine changes stays apart.
const std::vector<Statistic> &statistics() {
    using R = const BehaviorRun &;
    static const std::vector<Statistic> list = [] {
        std::vector<Statistic> s{
            {"Simulated enemies (mean)", "simulated_enemies", "%.2f",
             [](R t) { return ratio(double(t.enemy_ticks), double(t.ticks)); }},
            {"Resident enemies (mean)", "resident_enemies", "%.2f",
             [](R t) { return ratio(double(t.resident_ticks), double(t.ticks)); }},
            {"Spawns / min", "spawns_per_min", "%.2f",
             [](R t) { return ratio(double(t.spawns), double(t.ticks) / ticks_per_minute); }},
            {"Player kills / min", "kills_per_min", "%.2f",
             [](R t) { return ratio(double(t.kills), double(t.ticks) / ticks_per_minute); }},
            {"Contacts with the player / min", "contacts_per_min", "%.2f",
             [](R t) { return ratio(double(t.contacts), double(t.ticks) / ticks_per_minute); }},
            {"Kamikaze contacts / min", "kamikaze_contacts_per_min", "%.2f",
             [](R t) { return ratio(double(t.kamikaze_contacts), double(t.ticks) / ticks_per_minute); }},
            {"Damage to player / min", "damage_per_min", "%.1f",
             [](R t) { return ratio(t.damage, double(t.ticks) / ticks_per_minute); }},
            {"Player deaths / 10 min", "deaths_per_10_min", "%.2f",
             [](R t) { return ratio(double(t.deaths), double(t.ticks) / (10 * ticks_per_minute)); }},
            {"Arrows / enemy-min", "arrows_per_enemy_min", "%.2f",
             [](R t) { return ratio(double(t.arrows), double(t.enemy_ticks) / ticks_per_minute); }},
            {"Time in wander (%)", "wander_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.state_ticks[0]), double(t.enemy_ticks)); }},
            {"Time in attack (%)", "attack_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.state_ticks[1]), double(t.enemy_ticks)); }},
            {"Time in pursue (%)", "pursue_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.state_ticks[2]), double(t.enemy_ticks)); }},
            {"Time in recover (%)", "recover_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.state_ticks[3]), double(t.enemy_ticks)); }},
            {"Time in kamikaze (%)", "kamikaze_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.state_ticks[4]), double(t.enemy_ticks)); }},
            {"Sightings from wander / enemy-min", "sightings_per_enemy_min", "%.2f",
             [](R t) { return ratio(double(t.sightings), double(t.enemy_ticks) / ticks_per_minute); }},
            {"Pursuits / enemy-min", "pursuits_per_enemy_min", "%.2f",
             [](R t) { return ratio(double(t.pursuits), double(t.enemy_ticks) / ticks_per_minute); }},
            {"Pursuits that find the player (%)", "pursuit_found_percent", "%.1f",
             [](R t) {
                 return 100 * ratio(double(t.pursuit_found), double(t.pursuit_found + t.pursuit_gave_up));
             }},
            {"Pursuit duration (s)", "pursuit_s", "%.2f",
             [](R t) {
                 return ratio(double(t.pursuit_ticks) / ticks_per_second,
                              double(t.pursuit_found + t.pursuit_gave_up));
             }},
            {"Recoveries / enemy-min", "recoveries_per_enemy_min", "%.2f",
             [](R t) { return ratio(double(t.recoveries), double(t.enemy_ticks) / ticks_per_minute); }},
            {"Recoveries that reload (%)", "recoveries_reload_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.recover_to_pursue), double(t.recoveries)); }},
            {"Kamikaze entries / enemy-min", "kamikazes_per_enemy_min", "%.2f",
             [](R t) { return ratio(double(t.kamikazes), double(t.enemy_ticks) / ticks_per_minute); }},
            {"Route-following ticks without a route (%)", "routeless_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.routeless_ticks), double(t.following_ticks)); }},
            {"Stuck episodes / enemy-min", "stuck_per_enemy_min", "%.3f",
             [](R t) { return ratio(double(t.stuck), double(t.enemy_ticks) / ticks_per_minute); }},
            {"Ticks overlapping a wall (%)", "wall_overlap_percent", "%.2f",
             [](R t) { return 100 * ratio(double(t.overlap_ticks), double(t.enemy_ticks)); }},
            {"Attack distance (cells)", "attack_distance_cells", "%.2f",
             [](R t) { return ratio(t.attack_distance / cell, double(t.attack_distance_ticks)); }},
            {"Time per tick (µs)", "tick_us", "%.1f",
             [](R t) { return 1e6 * ratio(t.seconds, double(t.ticks)); }},
            {"Slowest tick (ms)", "slowest_tick_ms", "%.2f", [](R t) { return 1e3 * t.slowest_tick; }},
        };
        return s;
    }();
    return list;
}

/// `value` printed by `format`, as printf() would.
std::string formatted(const char *format, double value) {
    char text[64];
    std::snprintf(text, sizeof text, format, value);
    return text;
}

std::string hex(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}
} // namespace

BehaviorRun play_behavior(std::uint32_t seed, Difficulty difficulty, std::uint64_t ticks, WanderMode wander,
                          const PathSettings &paths, std::ostream *events, const EnemyTuning &forces) {
    auto application = std::make_unique<Application>(seed, difficulty);
    application->ups = kinetra_lab::fastest_ups;
    const double elapsed_per_tick = 1.0 / static_cast<double>(application->ups);
    auto &world = application->simulation();
    world.enemy_tuning().wander = wander;
    world.enemy_tuning().paths = paths;
    world.enemy_tuning().wander_force = forces.wander_force;
    world.enemy_tuning().attack_force = forces.attack_force;
    world.enemy_tuning().pursue_force = forces.pursue_force;
    world.enemy_tuning().recover_force = forces.recover_force;
    world.enemy_tuning().kamikaze_force = forces.kamikaze_force;
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = initial_zoom;
    Player player(seed);
    Observer observer(world, events);
    BehaviorRun run;
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        const auto commands = player.commands(*application);
        observer.before();
        const auto started = std::chrono::steady_clock::now();
        application->advance(elapsed_per_tick, commands, camera);
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - started;
        run.seconds += took.count();
        run.slowest_tick = std::max(run.slowest_tick, took.count());
        if (application->ticks_run() != 1)
            throw std::runtime_error("Expected exactly one simulation update for each scripted input");
        observer.after(*application, tick, run);
    }
    observer.finish(run);
    return run;
}

BenchAdapter::BenchAdapter(const kinetra::Experiment &experiment,
                           std::span<const std::string> variant_settings, double seconds) {
    if (variant_settings.size() != experiment.variants.size())
        throw std::invalid_argument("Every variant needs its settings");
    for (const auto &name : experiment.scenarios) {
        difficulties_.push_back(difficulty_of(name));
        scenarios_.push_back(name);
    }
    for (std::size_t v = 0; v < experiment.variants.size(); ++v)
        variants_.push_back(parse_variant(experiment.variants[v], variant_settings[v]));
    const double ticks = seconds * ticks_per_second;
    if (!(ticks > 0) || ticks > double(most_ticks))
        throw std::runtime_error("seconds must give 1 to 100000000 ticks");
    // Rounded up, so a run lasts at least the seconds asked; the tolerance keeps 180 s at 10,800
    // ticks.
    ticks_ = std::max<std::uint64_t>(1, std::uint64_t(std::ceil(ticks - 1e-9 * ticks)));
}

BehaviorRun BenchAdapter::run(const kinetra::ExperimentRun &run,
                              const std::optional<std::filesystem::path> &event_log) const {
    const auto &variant = variants_.at(run.variant);
    const auto difficulty = difficulties_.at(run.scenario);
    if (!event_log)
        return play_behavior(run.seed, difficulty, ticks_, variant.wander, variant.paths, nullptr,
                             variant.forces);
    std::ostringstream events;
    auto result =
        play_behavior(run.seed, difficulty, ticks_, variant.wander, variant.paths, &events, variant.forces);
    write_file(*event_log, events.str());
    return result;
}

void BenchAdapter::write_values(std::ostream &out, const BehaviorRun &r) const {
    out << r.ticks << ',' << r.enemy_ticks << ',' << r.resident_ticks;
    for (const auto ticks : r.state_ticks)
        out << ',' << ticks;
    out << ',' << r.spawns << ',' << r.kills << ',' << r.contacts << ',' << r.kamikaze_contacts << ','
        << r.retired << ',' << std::setprecision(17) << r.damage << std::setprecision(6) << ',' << r.deaths
        << ',' << r.arrows << ',' << r.sightings << ',' << r.pursuits << ',' << r.pursuit_found << ','
        << r.pursuit_gave_up << ',' << r.pursuit_ticks << ',' << r.recoveries << ',' << r.recover_to_pursue
        << ',' << r.recover_to_kamikaze << ',' << r.kamikazes << ',' << r.following_ticks << ','
        << r.routeless_ticks << ',' << r.stuck << ',' << r.overlap_ticks << ',' << std::setprecision(17)
        << r.attack_distance << std::setprecision(6) << ',' << r.attack_distance_ticks << ','
        << hex(r.fingerprint) << ',' << std::setprecision(17) << r.turning_per_cell << ',' << r.peak_curvature
        << ',' << r.path_length_ratio << std::setprecision(6) << ',' << r.measured_legs << ','
        << r.smoothing_fallbacks;
}

std::filesystem::path BenchAdapter::event_file(const kinetra::ExperimentRun &run) const {
    return std::filesystem::path(variants_.at(run.variant).name) /
           (scenarios_.at(run.scenario) + '-' + std::to_string(run.seed) + ".csv");
}

namespace {
/// The index of `name` among BenchAdapter::columns.
std::size_t column_index(std::string_view name) {
    std::size_t index = 0, start = 0;
    const auto names = BenchAdapter::columns;
    while (true) {
        const auto end = names.find(',', start);
        if (names.substr(start, end - start) == name)
            return index;
        if (end == std::string_view::npos)
            throw std::logic_error("No column " + std::string(name));
        start = end + 1;
        ++index;
    }
}

/// Columns of runs.csv: the compared ones, then elapsed_ms, ticks_per_second and replay.
const std::size_t compared_columns =
    std::size_t(std::count(BenchAdapter::columns.begin(), BenchAdapter::columns.end(), ',')) + 1;
const std::size_t runs_columns = compared_columns + 3;

/// The number in the field of column `name` of a runs.csv line.
double number_field(std::span<const std::string> fields, std::string_view name) {
    const auto &field = fields[name == "ticks_per_second" ? compared_columns + 1 : column_index(name)];
    std::size_t used = 0;
    double value = 0;
    try {
        value = std::stod(field, &used);
    } catch (const std::exception &) {
        used = 0;
    }
    if (used == 0 || used != field.size() || !std::isfinite(value))
        throw std::runtime_error("Column " + std::string(name) + " holds no number: " + field);
    return value;
}
} // namespace

std::vector<double> BenchMetrics::values(std::span<const std::string> fields) const {
    if (fields.size() != runs_columns)
        throw std::runtime_error("A line of runs.csv has " + std::to_string(fields.size()) + " fields, not " +
                                 std::to_string(runs_columns));
    const auto field = [&](std::string_view name) { return number_field(fields, name); };
    const double ended = field("pursuit_found") + field("pursuit_gave_up");
    const std::array<double, metrics.size()> values{
        field("overlap_ticks"),
        field("stuck"),
        field("routeless_ticks"),
        ended > 0 ? field("pursuit_found") / ended : 0,
        ended > 0 ? field("pursuit_ticks") / double(ticks_per_second) / ended : 0,
        field("turning_per_cell"),
        field("peak_curvature"),
        field("path_length_ratio"),
        field("smoothing_fallbacks"),
        field("ticks_per_second"),
    };
    return {values.begin(), values.end()};
}

std::vector<std::vector<BehaviorTotals>> total_runs(const BenchAdapter &adapter,
                                                    std::span<const kinetra::ExperimentRun> runs,
                                                    std::span<const BehaviorRun> results) {
    std::vector<std::vector<BehaviorTotals>> totals(adapter.variants().size(),
                                                    std::vector<BehaviorTotals>(adapter.scenarios().size()));
    for (std::size_t i = 0; i < runs.size(); ++i) {
        auto &total = totals.at(runs[i].variant).at(runs[i].scenario);
        auto &sum = total.sum;
        const auto &r = results[i];
        ++total.runs;
        sum.ticks += r.ticks;
        sum.enemy_ticks += r.enemy_ticks;
        sum.resident_ticks += r.resident_ticks;
        for (std::size_t s = 0; s < sum.state_ticks.size(); ++s)
            sum.state_ticks[s] += r.state_ticks[s];
        sum.spawns += r.spawns;
        sum.kills += r.kills;
        sum.contacts += r.contacts;
        sum.kamikaze_contacts += r.kamikaze_contacts;
        sum.retired += r.retired;
        sum.damage += r.damage;
        sum.deaths += r.deaths;
        sum.arrows += r.arrows;
        sum.sightings += r.sightings;
        sum.pursuits += r.pursuits;
        sum.pursuit_found += r.pursuit_found;
        sum.pursuit_gave_up += r.pursuit_gave_up;
        sum.pursuit_ticks += r.pursuit_ticks;
        sum.recoveries += r.recoveries;
        sum.recover_to_pursue += r.recover_to_pursue;
        sum.recover_to_kamikaze += r.recover_to_kamikaze;
        sum.kamikazes += r.kamikazes;
        sum.following_ticks += r.following_ticks;
        sum.routeless_ticks += r.routeless_ticks;
        sum.stuck += r.stuck;
        sum.overlap_ticks += r.overlap_ticks;
        sum.attack_distance += r.attack_distance;
        sum.attack_distance_ticks += r.attack_distance_ticks;
        sum.seconds += r.seconds;
        sum.slowest_tick = std::max(sum.slowest_tick, r.slowest_tick);
        // The behavior benchmark's combination of its seeds' fingerprints, in seed order.
        sum.fingerprint = sum.fingerprint * 31 + r.fingerprint;
    }
    return totals;
}

void BenchAdapter::report(std::ostream &out, const std::optional<std::filesystem::path> &output,
                          std::span<const kinetra::ExperimentRun> runs,
                          std::span<const BehaviorRun> results) const {
    const auto totals = total_runs(*this, runs, results);
    std::ostringstream csv;
    csv << "variant,scenario,runs";
    for (const auto &statistic : statistics())
        csv << ',' << statistic.column;
    csv << ",fingerprint\n";
    for (std::size_t v = 0; v < variants_.size(); ++v) {
        std::vector<std::size_t> scenarios;
        for (std::size_t s = 0; s < scenarios_.size(); ++s)
            if (totals[v][s].runs > 0)
                scenarios.push_back(s);
        if (scenarios.empty())
            continue;
        out << "\nVariant " << variants_[v].name << ", " << totals[v][scenarios.front()].runs
            << " seeds per difficulty\n\n| Statistic |";
        for (const auto s : scenarios)
            out << ' ' << scenarios_[s] << " |";
        out << "\n| --- |";
        for (std::size_t i = 0; i < scenarios.size(); ++i)
            out << " --- |";
        out << '\n';
        for (const auto &statistic : statistics()) {
            out << "| " << statistic.label << " |";
            for (const auto s : scenarios)
                out << ' ' << formatted(statistic.format, statistic.value(totals[v][s].sum)) << " |";
            out << '\n';
        }
        out << "\nFingerprint:";
        for (const auto s : scenarios)
            out << ' ' << hex(totals[v][s].sum.fingerprint);
        out << '\n';
        for (const auto s : scenarios) {
            csv << variants_[v].name << ',' << scenarios_[s] << ',' << totals[v][s].runs;
            for (const auto &statistic : statistics())
                csv << ',' << formatted(statistic.format, statistic.value(totals[v][s].sum));
            csv << ',' << hex(totals[v][s].sum.fingerprint) << '\n';
        }
    }
    if (output)
        write_file(*output / "statistics.csv", csv.str());
}
} // namespace dotio::testing
