#include "dotio/testing/bench_adapter.h"
#include "dotio/ai/pursuit_search.h"
#include "dotio/application.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/testing/path_measure.h"
#include "kinetra_lab/testing/path_smoothing_names.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/pursuit_game.h>
#include <kinetra/simulation/random.h>
#include <kinetra/simulation/retrograde.h>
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
#include <queue>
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

// --- The cells as a graph (#248). ------------------------------------------------------

/// The free cells of a rectangle of `rows` × `columns` cells as a graph, linked as plan_route
/// links them: eight neighbors, a diagonal only where both cells beside it are free. Vertices
/// are numbered row by row, so every link runs from the lower vertex.
struct CellGraph {
    int rows{}, columns{};
    /// The vertex of each cell, row by row; -1 for a blocked cell.
    std::vector<int> vertex;
    /// The cell of each vertex, row and column.
    std::vector<std::pair<int, int>> cells;
    std::vector<kinetra::DirectedEdge> links;

    /// The place of cell (row, column) in `vertex`, which must lie in the rectangle.
    std::size_t place(int row, int column) const {
        return std::size_t(row) * std::size_t(columns) + std::size_t(column);
    }
    int at(int row, int column) const {
        return row < 0 || column < 0 || row >= rows || column >= columns ? -1 : vertex[place(row, column)];
    }
};

/// The graph of the cells of a `height` × `width` rectangle that `free(row, column)` takes.
template <class Free> CellGraph cell_graph(int height, int width, Free free) {
    CellGraph graph{.rows = height, .columns = width, .vertex = {}, .cells = {}, .links = {}};
    graph.vertex.assign(std::size_t(height) * std::size_t(width), -1);
    for (int row = 0; row < height; ++row)
        for (int column = 0; column < width; ++column)
            if (free(row, column)) {
                graph.vertex[graph.place(row, column)] = int(graph.cells.size());
                graph.cells.emplace_back(row, column);
            }
    // East, then the three neighbors of the next row: each link once, from the lower vertex.
    constexpr std::array<std::pair<int, int>, 4> forward{{{0, 1}, {1, -1}, {1, 0}, {1, 1}}};
    for (const auto &[row, column] : graph.cells)
        for (const auto &[dr, dc] : forward) {
            const int to = graph.at(row + dr, column + dc);
            if (to < 0 ||
                (dr != 0 && dc != 0 && (graph.at(row + dr, column) < 0 || graph.at(row, column + dc) < 0)))
                continue;
            graph.links.push_back({std::size_t(graph.at(row, column)), std::size_t(to)});
        }
    return graph;
}

/// The vertices of `graph` that `from` reaches over its links, `from` included.
std::vector<std::uint8_t> reached(const CellGraph &graph, int from) {
    std::vector<std::vector<int>> next(graph.cells.size());
    for (const auto &link : graph.links) {
        next[link.from].push_back(int(link.to));
        next[link.to].push_back(int(link.from));
    }
    std::vector<std::uint8_t> seen(graph.cells.size(), 0);
    std::queue<int> open;
    seen[std::size_t(from)] = 1;
    open.push(from);
    while (!open.empty()) {
        const int vertex = open.front();
        open.pop();
        for (const int to : next[std::size_t(vertex)])
            if (!seen[std::size_t(to)]) {
                seen[std::size_t(to)] = 1;
                open.push(to);
            }
    }
    return seen;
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

/// Ticks between two decisions of the evader and the kiter: the enemies' 20 Hz.
constexpr std::uint64_t player_decision_ticks = 3;
/// Ticks the evader remembers an enemy it saw: two simulated seconds.
constexpr std::uint64_t evader_memory_ticks = std::uint64_t{2} * ticks_per_second;
/// Cells from the player's cell to the edge of the evader's and the kiter's window: 25 × 25
/// cells, as the pursuers' search (#248).
constexpr int window_reach = 12;
/// Distance at which the kiter keeps its enemy, in legacy pixels: the edge of its range.
constexpr float kite_distance = 0.9f * shooting_range;
/// Distance to its goal's center within which the evader or the kiter stands still.
constexpr float goal_reach = 5;

/// The scripted player (#248, D8). Every strategy is deterministic for a seed: its own
/// generator, and the world's state. It only reads the world and answers with ordinary
/// commands, and plans with kinetra::WeightedGrid and kinetra::PursuitGame, so it does not
/// depend on the enemy route planning it measures.
///
/// The walker walks to random free cells 6 to 16 cells away and shoots at the nearest enemy in
/// sight. The evader and the kiter decide every third tick, as the enemies do, on the 25 × 25
/// cells around the player's cell, and walk as the walker while they have nothing to do.
class Player {
  public:
    Player(std::uint32_t seed, PlayerStrategy strategy)
        : random_(seed ^ 0x504C4159u),
          strategy_(strategy == PlayerStrategy::mixed ? mixed_strategy(seed) : strategy) {}

    Commands commands(Application &application) {
        auto &world = application.simulation();
        const auto position = world.get_player().body.position;
        const auto offset = world.world_offset();
        if (offset != offset_ || world.reset_count() != resets_) {
            route_.clear(); // The window moved or the player respawned: the route is stale.
            // What the evader saw and the goal move with the window; a respawn forgets them.
            const auto shift = offset - offset_;
            for (auto &enemy : seen_)
                if (enemy)
                    enemy->position -= shift;
            if (goal_)
                *goal_ -= shift;
            if (world.reset_count() != resets_) {
                seen_.clear();
                goal_.reset();
            }
            offset_ = offset;
            resets_ = world.reset_count();
        }
        const std::uint64_t tick = ticks_++;
        if (strategy_ != PlayerStrategy::walker) {
            remember(application, position, tick);
            if (tick % player_decision_ticks == 0)
                goal_ = strategy_ == PlayerStrategy::evader ? evade(application, position, tick)
                                                            : kite(application, position);
        }
        Commands commands;
        if (goal_) {
            // Evading or kiting: toward the goal cell's center; a later walk plans anew.
            route_.clear();
            const auto to = *goal_ - position;
            const float distance = kinetra::length(to);
            if (distance > goal_reach)
                commands.direction = {to.x / distance, -to.y / distance};
        } else {
            walk(application, position, commands);
        }
        if (strategy_ != PlayerStrategy::evader)
            if (const auto *target = nearest_visible_enemy(application, position)) {
                commands.aim = to_world(target->body.position);
                commands.shoot = true;
            }
        return commands;
    }

  private:
    /// The walker's step: toward the next waypoint of its walk, planning a new walk at the end
    /// of one or when it stopped getting closer.
    void walk(Application &application, kinetra::Vec2 position, Commands &commands) {
        if (next_ >= route_.size() || ++waiting_ > player_patience_ticks)
            plan(application, position);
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
    }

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

    const Enemy *nearest_visible_enemy(Application &application, kinetra::Vec2 position,
                                       float range = shooting_range) {
        const Enemy *nearest = nullptr;
        float nearest_distance = range;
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

    /// The cells within window_reach of the player's cell as a graph, its border cells the exits
    /// to the rest of the maze; the window's corner cell in `corner`.
    static CellGraph window(Application &application, kinetra::Vec2 position, std::pair<int, int> &corner) {
        const int row = int(position.y / cell), column = int(position.x / cell);
        corner = {std::max(0, row - window_reach), std::max(0, column - window_reach)};
        const int last_row = std::min(rows - 1, row + window_reach);
        const int last_column = std::min(columns - 1, column + window_reach);
        return cell_graph(last_row - corner.first + 1, last_column - corner.second + 1, [&](int r, int c) {
            return !wall(application, corner.first + r, corner.second + c);
        });
    }

    static kinetra::Vec2 center(std::pair<int, int> corner, std::pair<int, int> cell_in_window) {
        return {(float(corner.second + cell_in_window.second) + 0.5f) * cell,
                (float(corner.first + cell_in_window.first) + 0.5f) * cell};
    }

    /// Remembers where the evader saw each enemy in sight and when, by pool slot.
    void remember(Application &application, kinetra::Vec2 position, std::uint64_t tick) {
        auto &enemies = application.simulation().get_enemies();
        seen_.resize(enemies.get_capacity());
        std::size_t slot = 0;
        for (const auto &enemy : enemies) {
            if (enemy.is_active && !enemy.frozen &&
                kinetra::length(enemy.body.position - position) <= float(window_reach) * cell &&
                !sight_blocked(application, position, enemy.body.position))
                seen_[slot] = Seen{enemy.body.position, tick};
            ++slot;
        }
    }

    /// The evader's goal: the center of the linked cell, or its own, where it keeps the most
    /// territory against the enemies seen in the last two seconds, one round of #248's game
    /// without search, a cell in their sight last; none when it saw no enemy in the window.
    std::optional<kinetra::Vec2> evade(Application &application, kinetra::Vec2 position, std::uint64_t tick) {
        std::pair<int, int> corner;
        const auto graph = window(application, position, corner);
        const int self =
            graph.at(int(position.y / cell) - corner.first, int(position.x / cell) - corner.second);
        if (self < 0)
            return std::nullopt;
        // The nearest four enemies seen recently, by slot on a tie, on a cell of the window.
        std::vector<std::pair<float, std::size_t>> recent;
        for (std::size_t slot = 0; slot < seen_.size(); ++slot)
            if (seen_[slot] && tick - seen_[slot]->tick <= evader_memory_ticks)
                recent.emplace_back(kinetra::length(seen_[slot]->position - position), slot);
        std::sort(recent.begin(), recent.end());
        std::vector<std::size_t> pursuers;
        for (const auto &[distance, slot] : recent) {
            const auto at = seen_[slot]->position;
            const int vertex = graph.at(int(at.y / cell) - corner.first, int(at.x / cell) - corner.second);
            if (vertex >= 0 && pursuers.size() < kinetra::pursuit_max_pursuers)
                pursuers.push_back(std::size_t(vertex));
        }
        if (pursuers.empty())
            return std::nullopt;
        std::vector<std::size_t> exits;
        for (std::size_t v = 0; v < graph.cells.size(); ++v) {
            const auto [r, c] = graph.cells[v];
            if (r == 0 || c == 0 || r == graph.rows - 1 || c == graph.columns - 1)
                exits.push_back(v);
        }
        kinetra::PursuitRules rules;
        rules.pursuer_speeds.assign(pursuers.size(), kinetra::pursuit_equal_speed);
        rules.capture = [&](std::size_t pursuer, std::size_t evader) {
            return !sight_blocked(application, center(corner, graph.cells[pursuer]),
                                  center(corner, graph.cells[evader]));
        };
        const kinetra::PursuitGame game(graph.cells.size(), graph.links, exits, rules);
        const auto start = game.start(std::size_t(self), pursuers);
        std::vector<std::size_t> moves;
        game.moves(start, moves);
        // In the game's order, farthest from the nearest pursuer first, so a tie runs away.
        std::size_t best = moves.front();
        long long best_score = std::numeric_limits<long long>::min();
        for (const auto move : moves) {
            const auto next = game.apply(start, move);
            const long long score =
                game.captured(next) ? -1 : static_cast<long long>(game.evaluation(next).territory);
            if (score > best_score) {
                best = move;
                best_score = score;
            }
        }
        return center(corner, graph.cells[best]);
    }

    /// The kiter's goal: the center of the linked cell, or its own, whose distance to the
    /// nearest enemy in sight is nearest kite_distance, among those that keep it in sight if
    /// any does; none when no enemy in the window is in sight.
    std::optional<kinetra::Vec2> kite(Application &application, kinetra::Vec2 position) {
        const auto *enemy = nearest_visible_enemy(application, position, float(window_reach) * cell);
        if (!enemy)
            return std::nullopt;
        std::pair<int, int> corner;
        const auto graph = window(application, position, corner);
        const int row = int(position.y / cell) - corner.first,
                  column = int(position.x / cell) - corner.second;
        if (graph.at(row, column) < 0)
            return std::nullopt;
        // Its own cell first, then the linked cells in the game's order of vertices: a tie
        // keeps the first.
        const auto self = std::size_t(graph.at(row, column));
        std::vector<std::size_t> candidates{self};
        for (const auto &link : graph.links)
            if (link.from == self || link.to == self)
                candidates.push_back(link.from == self ? link.to : link.from);
        std::sort(candidates.begin() + 1, candidates.end());
        std::optional<kinetra::Vec2> best;
        bool best_sees = false;
        float best_miss = std::numeric_limits<float>::infinity();
        for (const auto vertex : candidates) {
            const auto goal = center(corner, graph.cells[vertex]);
            const bool sees = !sight_blocked(application, goal, enemy->body.position);
            const float miss = std::abs(kinetra::length(enemy->body.position - goal) - kite_distance);
            if ((sees && !best_sees) || (sees == best_sees && miss < best_miss)) {
                best = goal;
                best_sees = sees;
                best_miss = miss;
            }
        }
        return best;
    }

    /// Where and when the evader last saw an enemy.
    struct Seen {
        kinetra::Vec2 position;
        std::uint64_t tick;
    };

    std::mt19937 random_;
    PlayerStrategy strategy_;
    std::vector<kinetra::Vec2> route_;
    std::size_t next_{};
    int waiting_{};
    float best_{std::numeric_limits<float>::infinity()};
    kinetra::Vec2 offset_{};
    std::uint64_t resets_{};
    std::uint64_t ticks_{};
    std::vector<std::optional<Seen>> seen_;
    std::optional<kinetra::Vec2> goal_;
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
/// The largest budget a variant may give one search (#248, step 9): nodes or iterations.
constexpr long long most_budget = 1000000;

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

/// What a scenario's name asks: `capture-1`, `capture-2`, `capture-3`, or a difficulty with an
/// optional player after a colon.
BenchScenario scenario_of(const std::string &name) {
    if (name == "capture-1" || name == "capture-2" || name == "capture-3")
        return {.difficulty = Difficulty::medium,
                .player = PlayerStrategy::walker,
                .capture_pursuers = std::size_t(name.back() - '0')};
    const auto colon = name.find(':');
    const auto difficulty = name.substr(0, colon);
    BenchScenario scenario;
    if (difficulty == "easy")
        scenario.difficulty = Difficulty::easy;
    else if (difficulty == "medium")
        scenario.difficulty = Difficulty::medium;
    else if (difficulty == "hard")
        scenario.difficulty = Difficulty::hard;
    else if (difficulty == "legendary")
        scenario.difficulty = Difficulty::legendary;
    else
        throw std::runtime_error(
            "Unknown scenario " + name +
            "; Dotio knows easy, medium, hard and legendary, each with :mixed, :evader or :kiter, "
            "and capture-1, capture-2 and capture-3");
    if (colon == std::string::npos)
        return scenario;
    const auto player = name.substr(colon + 1);
    if (player == "mixed")
        scenario.player = PlayerStrategy::mixed;
    else if (player == "evader")
        scenario.player = PlayerStrategy::evader;
    else if (player == "kiter")
        scenario.player = PlayerStrategy::kiter;
    else
        throw std::runtime_error("Unknown player " + player + " in scenario " + name +
                                 "; Dotio's players are mixed, evader and kiter");
    return scenario;
}

// --- The capture game (#248). ------------------------------------------------------------

/// Cells on a side of a capture arena.
constexpr int arena_size = 16;
/// Fewest cells of an arena's largest connected part.
constexpr std::size_t arena_least_cells = 64;
/// Cells on a side of a district of Dotio's terrain, and the districts an arena is drawn from on
/// a side.
constexpr int district_size = 32, arena_districts = 8;
/// Fewest rounds to capture under best play of a start.
constexpr std::size_t capture_least_rounds = 4;
/// Three pursuers (capture-3, #248's step 9): the fewest moves from the evader to each pursuer's
/// start, the evader's search budget in nodes, and the rounds after which a game ends uncaptured.
constexpr std::size_t three_least_distance = 6;
constexpr std::uint64_t three_evader_budget = 20000;
constexpr std::size_t three_cap_rounds = 60;
/// The second words of the seed sequences of the arena's and the start's streams.
constexpr std::uint32_t arena_stream = 0x41524E41;  // "ARNA"
constexpr std::uint32_t start_stream = 0x53545254;  // "STRT"
constexpr std::uint32_t player_stream = 0x504C5952; // "PLYR"
constexpr std::uint32_t search_stream = 0x53524348; // "SRCH", the noise of the pursuers' search

/// Rounds that `moves` moves of a cycle of `cycle` moves per round take, the last begun one
/// counted.
std::size_t rounds_of(std::size_t moves, std::size_t cycle) {
    return (moves + cycle - 1) / cycle;
}

/// A variant's settings from its JSON object.
BenchVariant parse_variant(const std::string &name, const std::string &text) {
    const std::string where = "variants." + name;
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object())
        throw std::runtime_error(where + " must be a JSON object");
    BenchVariant variant{.name = name, .paths = {}, .forces = {}, .level = std::nullopt};
    // The level's settings apply once the strength is known, whatever the keys' order.
    std::optional<std::string> search;
    std::optional<std::uint64_t> budget;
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
        } else if (key == "strength") {
            // How well the enemies think (#248, D5).
            if (!value.is_number_integer() || value.get<long long>() < 0 ||
                value.get<long long>() > max_strength)
                throw std::runtime_error(where + ".strength must be a level from 0 to 4");
            variant.strength = value.get<int>();
        } else if (key == "search") {
            // Step 9 of #248: alpha-beta against Monte Carlo tree search at one level.
            if (!value.is_string() || (value != "alpha-beta" && value != "monte-carlo"))
                throw std::runtime_error(where + R"(.search must be "alpha-beta" or "monte-carlo")");
            search = value.get<std::string>();
        } else if (key == "budget") {
            if (!value.is_number_integer() || value.get<long long>() < 1 ||
                value.get<long long>() > most_budget)
                throw std::runtime_error(where + ".budget must be a whole number from 1 to " +
                                         std::to_string(most_budget));
            budget = value.get<std::uint64_t>();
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
    if (search || budget) {
        if (variant.strength == 0)
            throw std::runtime_error(where + ": search and budget need a strength of 1 or more");
        auto level = strength_levels.at(std::size_t(variant.strength));
        if (search)
            level.monte_carlo_from = *search == "alpha-beta" ? 0 : 1;
        if (budget)
            level.budget = *budget;
        variant.level = level;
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
            {"Capture gap (rounds per start)", "capture_gap_rounds", "%.2f",
             [](R t) { return ratio(double(t.capture_gap), double(t.capture_starts)); }},
            {"Optimal capture (rounds per start)", "capture_optimal_rounds", "%.2f",
             [](R t) { return ratio(double(t.capture_optimal), double(t.capture_starts)); }},
            {"Uncaptured starts (%)", "uncaptured_percent", "%.1f",
             [](R t) { return 100 * ratio(double(t.uncaptured), double(t.capture_starts)); }},
            {"Time per tick (µs)", "tick_us", "%.1f",
             [](R t) { return 1e6 * ratio(t.seconds, double(t.ticks)); }},
            {"Slowest tick (ms)", "slowest_tick_ms", "%.2f", [](R t) { return 1e3 * t.slowest_tick; }},
            {"Slowest decision (ms)", "slowest_decision_ms", "%.3f",
             [](R t) { return 1e3 * t.slowest_decision; }},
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

PlayerStrategy mixed_strategy(std::uint32_t seed) {
    std::seed_seq sequence{seed, player_stream};
    std::mt19937 random(sequence);
    constexpr std::array strategies{PlayerStrategy::walker, PlayerStrategy::evader, PlayerStrategy::kiter};
    return strategies[std::size_t(kinetra::uniform_index(random, int(strategies.size())))];
}

CaptureArena capture_arena(std::uint32_t seed) {
    std::seed_seq sequence{seed, arena_stream};
    std::mt19937 random(sequence);
    // The arena sits in a grid of walls one cell from its corner, so the grid's own sight test
    // stops at the arena's edge.
    Grid grid;
    for (int attempt = 0; attempt < 100; ++attempt) {
        const int row = int(kinetra::uniform_index(random, arena_districts)) * district_size +
                        int(kinetra::uniform_index(random, district_size - arena_size + 1));
        const int column = int(kinetra::uniform_index(random, arena_districts)) * district_size +
                           int(kinetra::uniform_index(random, district_size - arena_size + 1));
        grid.fill(1);
        for (int r = 0; r < arena_size; ++r)
            for (int c = 0; c < arena_size; ++c)
                grid.set_cell(1 + r, 1 + c, grid.terrain_cell(seed, row + r, column + c));
        const auto free =
            cell_graph(arena_size, arena_size, [&](int r, int c) { return grid.cell(1 + r, 1 + c) == 0; });
        // The largest connected part, the first of equal ones.
        std::vector<std::uint8_t> part, largest;
        std::vector<std::uint8_t> assigned(free.cells.size(), 0);
        std::size_t largest_size = 0;
        for (std::size_t v = 0; v < free.cells.size(); ++v) {
            if (assigned[v])
                continue;
            part = reached(free, int(v));
            const auto size = std::size_t(std::count(part.begin(), part.end(), std::uint8_t{1}));
            for (std::size_t w = 0; w < part.size(); ++w)
                assigned[w] |= part[w];
            if (size > largest_size) {
                largest_size = size;
                largest = part;
            }
        }
        if (largest_size < arena_least_cells)
            continue;
        const auto graph = cell_graph(arena_size, arena_size, [&](int r, int c) {
            const int v = free.at(r, c);
            return v >= 0 && largest[std::size_t(v)] != 0;
        });
        CaptureArena arena{.cells = graph.cells, .links = graph.links, .sight = {}};
        const std::size_t n = arena.cells.size();
        arena.sight.assign(n * n, 0);
        for (std::size_t a = 0; a < n; ++a)
            for (std::size_t b = a; b < n; ++b) {
                const auto from = Grid::center_of({1 + arena.cells[a].first, 1 + arena.cells[a].second});
                const auto to = Grid::center_of({1 + arena.cells[b].first, 1 + arena.cells[b].second});
                kinetra::Vec2 hit{};
                const auto sees = std::uint8_t(!grid.is_intersecting_any_cell({from, to}, hit));
                arena.sight[a * n + b] = arena.sight[b * n + a] = sees;
            }
        return arena;
    }
    throw std::runtime_error("No capture arena with " + std::to_string(arena_least_cells) +
                             " connected cells for seed " + std::to_string(seed));
}

namespace {
/// The pursuers' policy in the capture game at a strength (#248). Level 0 steps along a shortest
/// route to the evader, ties by vertex: the game's first move. Above, the pursuers play the line
/// of best play of the level's PursuitSearch, as the game's group does but without a reaction
/// time, which the abstract game has no clock for: a group as large as the level allows searches
/// together from the first pursuer's move of each round and plays its line's moves to the
/// round's end; a group of one, each pursuer alone in a game of its own. The noise draws from a
/// stream of the seed's own.
class CapturePolicy {
  public:
    CapturePolicy(const kinetra::PursuitGame &game, std::span<const kinetra::DirectedEdge> links,
                  const kinetra::PursuitRules &rules, const StrengthLevel &level, std::uint32_t seed)
        : game_(&game), level_(level) {

        std::seed_seq sequence{seed, search_stream};
        noise_.seed(sequence);
        if (level_.group_size == 0 || level_.group_size >= game.pursuer_count())
            return;
        auto alone = rules;
        alone.pursuer_speeds.assign(1, rules.pursuer_speeds.front());
        for (std::size_t i = 0; i < game.pursuer_count(); ++i)
            alone_.emplace_back(game.vertex_count(), links, std::span<const std::size_t>{}, alone);
    }

    /// The move of the pursuer to move in `state`, one of `moves` in the game's order.
    std::size_t move(const kinetra::PursuitState &state, const std::vector<std::size_t> &moves) {
        if (level_.group_size == 0)
            return moves.front();
        const std::size_t who = game_->mover(state.step) - 1;
        if (!alone_.empty()) {
            // Its own game, the evader just moved: the evader to its vertex, then the pursuer.
            const auto &own = alone_[who];
            const std::array at{state.pursuers[who]};
            const auto root = own.apply(own.start(state.evader, at), state.evader);
            const auto plan = search_.search(own, root, level_, noise_);
            return plan.line.empty() ? moves.front() : plan.line.front();
        }
        if (queued_.empty()) {
            // The group's moves up to the evader's next move.
            const auto plan = search_.search(*game_, state, level_, noise_);
            auto at = state;
            for (const auto move : plan.line) {
                if (game_->maximizing(at))
                    break;
                queued_.push_back(move);
                at = game_->apply(at, move);
            }
            if (queued_.empty())
                return moves.front();
        }
        const std::size_t move = queued_.front();
        queued_.erase(queued_.begin());
        return move;
    }

  private:
    const kinetra::PursuitGame *game_;
    StrengthLevel level_;
    std::vector<kinetra::PursuitGame> alone_;
    PursuitSearch search_;
    std::mt19937 noise_;
    std::vector<std::size_t> queued_;
};
} // namespace

namespace {
/// capture-3: three pursuers on the arena of `seed` against an evader that searches by alpha-beta
/// (see play_capture()).
BehaviorRun play_three(std::uint32_t seed, const StrengthLevel &level) {
    const auto started = std::chrono::steady_clock::now();
    const auto arena = capture_arena(seed);
    const std::size_t n = arena.cells.size();
    const auto rules = pursuit_rules(
        std::vector<std::uint32_t>(3, kinetra::pursuit_equal_speed),
        [&](std::size_t pursuer, std::size_t evader) { return arena.sight[pursuer * n + evader] != 0; });
    const kinetra::PursuitGame game(n, arena.links, {}, rules);
    // Route distances from the evader: a game of one pursuer whose evaluation is its distance.
    kinetra::PursuitRules apart_rules;
    apart_rules.weights = {.territory = 0, .exits = 0, .distance = 1};
    apart_rules.distance_cap = n;
    const auto apart = game.with_rules(std::move(apart_rules));
    std::seed_seq sequence{seed, start_stream};
    std::mt19937 random(sequence);
    // The start: the evader on a cell of its own, each pursuer on a cell at least
    // three_least_distance moves away and out of its sight.
    const std::size_t evader = std::size_t(kinetra::uniform_index(random, int(n)));
    std::vector<std::size_t> far;
    for (std::size_t v = 0; v < n; ++v) {
        const std::array at{v};
        const auto distance = std::size_t(apart.evaluate(apart.start(evader, at)));
        if (distance >= three_least_distance && distance < n && arena.sight[v * n + evader] == 0)
            far.push_back(v);
    }
    if (far.empty())
        throw std::runtime_error("The capture arena of seed " + std::to_string(seed) + " has no cell " +
                                 std::to_string(three_least_distance) + " moves from the evader's");
    std::vector<std::size_t> starts;
    for (int i = 0; i < 3; ++i)
        starts.push_back(far[std::size_t(kinetra::uniform_index(random, int(far.size())))]);
    auto state = game.start(evader, starts);

    CapturePolicy policy(game, arena.links, rules, level, seed);
    kinetra::AlphaBetaSearch<kinetra::PursuitGame> evader_search(
        {.max_depth = 64, .node_budget = three_evader_budget, .table_bits = 16});
    const std::size_t cycle = game.cycle_length();
    std::vector<std::size_t> moves;
    while (!game.captured(state) && state.moves < three_cap_rounds * cycle) {
        moves.clear();
        game.moves(state, moves);
        std::size_t move = 0;
        if (!game.maximizing(state)) {
            move = policy.move(state, moves);
        } else {
            const auto line = evader_search.search(game, state).principal_variation;
            move = line.empty() ? moves.front() : line.front();
        }
        state = game.apply(state, move);
    }
    BehaviorRun run;
    run.ticks = state.moves;
    run.capture_starts = 1;
    // No exact value: the gap is the rounds to capture.
    run.capture_gap = game.captured(state) ? rounds_of(state.moves, cycle) : three_cap_rounds;
    run.uncaptured = game.captured(state) ? 0 : 1;
    run.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    run.slowest_tick = run.seconds;
    return run;
}
} // namespace

BehaviorRun play_capture(std::uint32_t seed, std::size_t pursuers, int strength,
                         const std::optional<StrengthLevel> &level) {
    if (strength < 0 || strength > max_strength)
        throw std::invalid_argument("The capture game plays the strengths 0 to " +
                                    std::to_string(max_strength));
    if (pursuers == 3)
        return play_three(seed, level ? *level : strength_levels.at(std::size_t(strength)));
    if (pursuers < 1 || pursuers > 2)
        throw std::invalid_argument("The capture game has one to three pursuers");
    const auto started = std::chrono::steady_clock::now();
    const auto arena = capture_arena(seed);
    const std::size_t n = arena.cells.size();
    // The pursuers' evaluation of the game (pursuit_rules()); the table and level 0's moves do
    // not depend on it.
    const auto rules = pursuit_rules(
        std::vector<std::uint32_t>(pursuers, kinetra::pursuit_equal_speed),
        [&](std::size_t pursuer, std::size_t evader) { return arena.sight[pursuer * n + evader] != 0; });
    const kinetra::PursuitGame game(n, arena.links, {}, rules);
    const auto value = kinetra::retrograde_analysis(game);
    const std::size_t cycle = game.cycle_length();
    // The starts: the evader to move at a round's start (step 0, the fastest digit of an index),
    // captured under best play in capture_least_rounds rounds or more.
    std::vector<std::size_t> starts;
    for (std::size_t index = 0; index < value.size(); index += cycle)
        if (value[index] != kinetra::retrograde_never &&
            rounds_of(value[index], cycle) >= capture_least_rounds)
            starts.push_back(index);
    if (starts.empty())
        throw std::runtime_error("The capture arena of seed " + std::to_string(seed) + " has no start of " +
                                 std::to_string(capture_least_rounds) + " rounds or more");
    std::seed_seq sequence{seed, start_stream};
    std::mt19937 random(sequence);
    const std::size_t start = starts[std::size_t(kinetra::uniform_index(random, int(starts.size())))];
    const std::size_t optimal = rounds_of(value[start], cycle);
    const std::size_t cap = 4 * optimal + 20;
    auto state = game.state_at(start);
    std::vector<std::size_t> moves;
    CapturePolicy policy(game, arena.links, rules, level ? *level : strength_levels.at(std::size_t(strength)),
                         seed);
    while (!game.captured(state) && state.moves < cap * cycle) {
        moves.clear();
        game.moves(state, moves);
        std::size_t move = 0;
        if (!game.maximizing(state)) {
            move = policy.move(state, moves);
        } else {
            // The table's best move, the latest capture or none (retrograde_never, the largest
            // value); a tie keeps the first in the game's order.
            std::optional<std::uint16_t> best;
            for (const auto candidate : moves) {
                const auto after = value[game.index(game.apply(state, candidate))];
                if (!best || after > *best) {
                    best = after;
                    move = candidate;
                }
            }
        }
        state = game.apply(state, move);
    }
    BehaviorRun run;
    run.ticks = state.moves;
    run.capture_starts = 1;
    run.capture_optimal = optimal;
    if (game.captured(state)) {
        run.capture_gap = rounds_of(state.moves, cycle) - optimal;
    } else {
        run.capture_gap = cap - optimal;
        run.uncaptured = 1;
    }
    run.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    run.slowest_tick = run.seconds;
    return run;
}

BehaviorRun play_behavior(std::uint32_t seed, Difficulty difficulty, std::uint64_t ticks, WanderMode wander,
                          const PathSettings &paths, std::ostream *events, PlayerStrategy strategy,
                          const EnemyTuning &forces, int strength,
                          const std::optional<StrengthLevel> &level) {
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
    world.enemy_tuning().strength = strength;
    validate(world.enemy_tuning());
    world.override_strength_level(level);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = initial_zoom;
    application->time_decisions(true);
    Player player(seed, strategy);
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
    run.slowest_decision = application->slowest_decision();
    return run;
}

BenchAdapter::BenchAdapter(const kinetra::Experiment &experiment,
                           std::span<const std::string> variant_settings, double seconds) {
    if (variant_settings.size() != experiment.variants.size())
        throw std::invalid_argument("Every variant needs its settings");
    for (const auto &name : experiment.scenarios) {
        settings_.push_back(scenario_of(name));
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
    const auto &scenario = settings_.at(run.scenario);
    if (scenario.capture_pursuers > 0) {
        // The abstract game alone: no simulation, so its event log has no events.
        if (event_log)
            write_file(*event_log, "tick,slot,event,detail\n");
        return play_capture(run.seed, scenario.capture_pursuers, variant.strength, variant.level);
    }
    if (!event_log)
        return play_behavior(run.seed, scenario.difficulty, ticks_, variant.wander, variant.paths, nullptr,
                             scenario.player, variant.forces, variant.strength, variant.level);
    std::ostringstream events;
    auto result = play_behavior(run.seed, scenario.difficulty, ticks_, variant.wander, variant.paths, &events,
                                scenario.player, variant.forces, variant.strength, variant.level);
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
        << r.smoothing_fallbacks << ',' << r.capture_gap << ',' << r.capture_optimal << ',' << r.uncaptured;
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
        field("capture_gap"),
        field("uncaptured"),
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
        sum.capture_gap += r.capture_gap;
        sum.capture_optimal += r.capture_optimal;
        sum.uncaptured += r.uncaptured;
        sum.capture_starts += r.capture_starts;
        sum.seconds += r.seconds;
        sum.slowest_tick = std::max(sum.slowest_tick, r.slowest_tick);
        sum.slowest_decision = std::max(sum.slowest_decision, r.slowest_decision);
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
