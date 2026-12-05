#include "dotio/ai/pursuit_search.h"

#include "dotio/entities/enemy.h"
#include "dotio/navigation/grid.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

namespace dotio {
namespace {
/// The first and the last cell of the window around `center`, clipped to the grid.
math::GridEntry first_cell(math::GridEntry center) {
    return {std::max(0, center.row - window_reach), std::max(0, center.column - window_reach)};
}
math::GridEntry last_cell(math::GridEntry center) {
    return {std::min(Grid::rows - 1, center.row + window_reach),
            std::min(Grid::columns - 1, center.column + window_reach)};
}

/// The most decision ticks the ring keeps: the slowest reaction, and the tick itself.
constexpr std::size_t ring_size = [] {
    int most = 0;
    for (const auto &level : strength_levels)
        most = std::max(most, level.reaction_decisions);
    return std::size_t(most) + 1;
}();
} // namespace

std::uint32_t speed_quarters(float pursuer_speed, float player_speed) {
    if (!(player_speed > 0) || !std::isfinite(pursuer_speed))
        return kinetra::pursuit_equal_speed;
    // kinetra::PursuitRules counts speeds in whole quarters of the evader's.
    const long quarters = std::lround(float(kinetra::pursuit_equal_speed) * pursuer_speed / player_speed);
    return std::uint32_t(std::clamp<long>(quarters, 1, long(kinetra::pursuit_max_speed)));
}

kinetra::PursuitRules pursuit_rules(std::vector<std::uint32_t> speeds, kinetra::PursuitCapture capture) {
    kinetra::PursuitRules rules;
    rules.pursuer_speeds = std::move(speeds);
    rules.capture = std::move(capture);
    rules.weights = pursuit_weights;
    rules.distance_cap = pursuit_distance_cap;
    return rules;
}

SearchWindow::SearchWindow(const Grid &grid, math::GridEntry center)
    : grid_(&grid), corner_(first_cell(center)), last_(last_cell(center)), revision_(grid.revision()),
      columns_(last_.column - corner_.column + 1) {
    const int rows = last_.row - corner_.row + 1;
    vertex_.assign(std::size_t(rows) * std::size_t(columns_), -1);
    for (int row = corner_.row; row <= last_.row; ++row)
        for (int column = corner_.column; column <= last_.column; ++column)
            if (grid.cell(row, column) == 0) {
                vertex_[std::size_t(row - corner_.row) * std::size_t(columns_) +
                        std::size_t(column - corner_.column)] = int(cells_.size());
                cells_.emplace_back(row, column);
            }
    // Each link once, from the lower vertex: east, then the three neighbors in the next row. A
    // diagonal needs both cells beside it free, as plan_route() asks.
    constexpr std::array<std::pair<int, int>, 4> forward{{{0, 1}, {1, -1}, {1, 0}, {1, 1}}};
    for (std::size_t from = 0; from < cells_.size(); ++from) {
        const auto [row, column] = std::pair{cells_[from].row, cells_[from].column};
        for (const auto &[dr, dc] : forward) {
            const auto to = vertex({row + dr, column + dc});
            if (!to || (dr != 0 && dc != 0 && (!vertex({row + dr, column}) || !vertex({row, column + dc}))))
                continue;
            links_.push_back({from, *to});
        }
        if (row == corner_.row || row == last_.row || column == corner_.column || column == last_.column)
            exits_.push_back(from);
    }
    sight_.assign(cells_.size() * cells_.size(), 0);
}

bool SearchWindow::matches(const Grid &grid, math::GridEntry center) const {
    return &grid == grid_ && grid.revision() == revision_ && first_cell(center) == corner_ &&
           last_cell(center) == last_;
}

std::optional<std::size_t> SearchWindow::vertex(math::GridEntry cell) const {
    if (cell.row < corner_.row || cell.row > last_.row || cell.column < corner_.column ||
        cell.column > last_.column)
        return std::nullopt;
    const int at = vertex_[std::size_t(cell.row - corner_.row) * std::size_t(columns_) +
                           std::size_t(cell.column - corner_.column)];
    return at < 0 ? std::nullopt : std::optional<std::size_t>(std::size_t(at));
}

bool SearchWindow::sees(std::size_t a, std::size_t b) const {
    const std::size_t n = cells_.size();
    std::uint8_t &known = sight_.at(a * n + b);
    if (known == 0) {
        kinetra::Vec2 hit{};
        const bool blocked =
            grid_->is_intersecting_any_cell({Grid::center_of(cells_[a]), Grid::center_of(cells_[b])}, hit);
        known = blocked ? 2 : 1;
        sight_[b * n + a] = known; // The sight test is symmetric.
    }
    return known == 1;
}

kinetra::PursuitCapture SearchWindow::capture() const {
    return [this](std::size_t pursuer, std::size_t evader) { return sees(pursuer, evader); };
}

NoisyPursuitGame::NoisyPursuitGame(const kinetra::PursuitGame &game,
                                   std::span<const std::array<int, cell_moves>> offsets)
    : game_(&game), offsets_(offsets.begin(), offsets.end()),
      keys_(std::size_t(2 * most_noise + 1) + (std::size_t{1} << kinetra::pursuit_max_pursuers)) {
    if (offsets_.size() != game.pursuer_count())
        throw std::invalid_argument("NoisyPursuitGame: " + std::to_string(offsets_.size()) +
                                    " rows of offsets for " + std::to_string(game.pursuer_count()) +
                                    " pursuers");
    for (const auto &row : offsets_)
        for (const int offset : row)
            if (offset < -most_offset || offset > most_offset)
                throw std::invalid_argument("NoisyPursuitGame: offset " + std::to_string(offset) +
                                            " is beyond " + std::to_string(most_offset));
}

NoisyPursuitState NoisyPursuitGame::apply(const State &state, Move move) const {
    State next{game_->apply(state.inner, move), state.noise, state.moved};
    const std::size_t who = game_->mover(state.inner.step);
    if (who == 0)
        return next;
    const auto bit = std::uint8_t(1u << (who - 1));
    if ((state.moved & bit) != 0)
        return next;
    // Its first move: staying is the first of its moves, then its linked vertices ascending.
    const std::size_t from = state.inner.pursuers[who - 1];
    const auto linked = game_->neighbors(from);
    const std::size_t k =
        move == from ? 0
                     : 1 + std::size_t(std::lower_bound(linked.begin(), linked.end(), move) - linked.begin());
    next.moved = std::uint8_t(state.moved | bit);
    next.noise += offsets_[who - 1].at(k);
    return next;
}

std::optional<kinetra::GameValue> NoisyPursuitGame::terminal_value(const State &state) const {
    const auto value = game_->terminal_value(state.inner);
    return value ? std::optional<kinetra::GameValue>(*value + state.noise) : std::nullopt;
}

std::uint64_t NoisyPursuitGame::hash(const State &state) const {
    return game_->hash(state.inner) ^ keys_[std::size_t(state.noise + most_noise)] ^
           keys_[std::size_t(2 * most_noise + 1) + state.moved];
}

PursuitPlan PursuitSearch::search(const kinetra::PursuitGame &game, const kinetra::PursuitState &root,
                                  const StrengthLevel &level, std::mt19937 &noise) {
    if (level.group_size == 0)
        throw std::invalid_argument("PursuitSearch: a strength level without a group searches nothing");
    if (!search_ || search_->settings().node_budget != level.node_budget)
        search_.emplace(
            kinetra::AlphaBetaSettings{.max_depth = 64, .node_budget = level.node_budget, .table_bits = 16});
    // A fixed number of draws per search, in pursuer and move order, whatever the position.
    std::vector<std::array<int, cell_moves>> offsets(game.pursuer_count());
    if (const int half = level.noise / 2; half > 0)
        for (auto &row : offsets)
            for (int &offset : row)
                offset = kinetra::uniform_index(noise, 2 * half + 1) - half +
                         (kinetra::uniform_index(noise, 2 * half + 1) - half);

    PursuitPlan plan;
    const auto pursuers = [&](const kinetra::PursuitState &state) {
        return std::vector<std::size_t>(state.pursuers.begin(),
                                        state.pursuers.begin() + std::ptrdiff_t(game.pursuer_count()));
    };
    if (game.terminal_value(root)) {
        plan.goals = pursuers(root);
        for (const auto vertex : plan.goals)
            plan.paths.push_back({vertex});
        return plan;
    }
    const NoisyPursuitGame noisy(game, offsets);
    const auto result = search_->search(noisy, NoisyPursuitState{.inner = root});
    plan.line = result.principal_variation;
    plan.depth = result.depth;
    plan.value = result.value;
    plan.nodes = result.nodes;
    // The goal: where the line puts each pursuer after the rounds a member looks ahead; the
    // path: the vertices each stands on on its way there.
    const std::size_t rounds = std::min(result.depth, goal_rounds);
    auto state = root;
    plan.paths.resize(game.pursuer_count());
    for (std::size_t i = 0; i < game.pursuer_count(); ++i)
        plan.paths[i].push_back(root.pursuers[i]);
    std::size_t closed = 0;
    for (const auto move : plan.line) {
        if (closed >= rounds)
            break;
        const std::size_t who = game.mover(state.step);
        const bool closes = game.closes_round(state.step);
        state = game.apply(state, move);
        if (who > 0)
            plan.paths[who - 1].push_back(move);
        closed += closes ? 1 : 0;
    }
    plan.goals = pursuers(state);
    return plan;
}

void PursuitPlanner::clear_goals(Simulation &world) {
    if (!goals_set_)
        return;
    for (auto &enemy : world.get_enemies())
        enemy.pursuit_goal.reset();
    goals_set_ = false;
}

void PursuitPlanner::forget(Simulation &world) {
    ring_.clear();
    shift(world);
}

void PursuitPlanner::shift(Simulation &world) {
    window_.reset();
    ranking_.reset();
    key_.reset();
    group_.reset();
    clear_goals(world);
}

std::optional<math::GridEntry> PursuitPlanner::seen_cell(const Simulation &world, int reaction) const {
    if (ring_.empty())
        return std::nullopt;
    const std::size_t back = std::min(std::size_t(reaction), ring_.size() - 1);
    const auto absolute = ring_[ring_.size() - 1 - back];
    if (!absolute)
        return std::nullopt;
    const auto corner = world.window_corner();
    const math::GridEntry cell{absolute->row - corner.row, absolute->column - corner.column};
    if (cell.row < 0 || cell.column < 0 || cell.row >= Grid::rows || cell.column >= Grid::columns)
        return std::nullopt;
    return cell;
}

void PursuitPlanner::plan(Simulation &world) {
    const StrengthLevel &level = strength_levels.at(std::size_t(world.enemy_tuning().strength));
    if (level.group_size == 0) {
        if (goals_set_ || !ring_.empty())
            forget(world);
        return;
    }
    // The ring: the player's cell of every decision tick, in the unbounded world, so a window
    // that streams keeps it.
    auto &player = world.get_player();
    const auto cell = Grid::cell_of(player.body.position);
    const auto corner = world.window_corner();
    ring_.push_back(cell.row < 0
                        ? std::nullopt
                        : std::optional(math::GridEntry{cell.row + corner.row, cell.column + corner.column}));
    if (ring_.size() > ring_size)
        ring_.erase(ring_.begin());

    clear_goals(world);
    group_.reset();
    const auto seen = seen_cell(world, level.reaction_decisions);
    if (!seen)
        return;
    const auto &grid = world.grid();
    if (!window_ || !window_->matches(grid, *seen)) {
        window_.emplace(grid, *seen);
        ranking_.reset();
        key_.reset();
    }
    const auto player_vertex = window_->vertex(*seen);
    if (!player_vertex)
        return;
    const std::size_t n = window_->vertex_count();
    if (!ranking_) {
        kinetra::PursuitRules rules;
        rules.distance_cap = n;
        ranking_.emplace(n, window_->links(), std::span<const std::size_t>{}, rules);
    }

    // The candidates: pursuers without sight on a cell of the window that reaches the player's,
    // by route distance in the window and then by slot.
    struct Candidate {
        std::size_t distance, slot, vertex;
    };
    std::vector<Candidate> candidates;
    auto &enemies = world.get_enemies();
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
        const auto &enemy = enemies[slot];
        if (!enemy.is_active || enemy.frozen ||
            !(enemy.is<Pursue>() || (enemy.is<Kamikaze>() && !enemy.line_of_sight)))
            continue;
        const auto vertex = window_->vertex(Grid::cell_of(enemy.body.position));
        if (!vertex)
            continue;
        const std::array at{*vertex};
        const std::size_t distance = ranking_->evaluation(ranking_->start(*player_vertex, at)).distance;
        if (distance < n)
            candidates.push_back({distance, slot, *vertex});
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
        return std::tie(a.distance, a.slot) < std::tie(b.distance, b.slot);
    });
    if (candidates.size() > level.group_size)
        candidates.resize(level.group_size);
    if (candidates.empty())
        return;

    // Each member at the speed where its state's push settles, against the player's.
    const auto &tuning = world.enemy_tuning();
    const float multiplier = world.difficulty_settings().movement_multiplier;
    const float player_speed = player.settling_speed(player.speed);
    std::vector<std::uint32_t> speeds;
    std::vector<std::size_t> vertices;
    std::vector<std::array<std::size_t, 3>> identities; // slot, generation, speed
    for (const auto &candidate : candidates) {
        const auto &enemy = enemies[candidate.slot];
        const float force = enemy.is<Kamikaze>() ? tuning.kamikaze_force : tuning.pursue_force;
        speeds.push_back(speed_quarters(enemy.settling_speed(force * multiplier), player_speed));
        vertices.push_back(candidate.vertex);
        identities.push_back({candidate.slot, std::size_t(enemy.generation()), speeds.back()});
    }
    std::sort(identities.begin(), identities.end());
    Key key{.player = *player_vertex, .members = {}, .level = tuning.strength};
    for (const auto &identity : identities)
        key.members.insert(key.members.end(), identity.begin(), identity.end());
    // The place of `slot` in the last search's order.
    const auto planned = [&](std::size_t slot) {
        return std::size_t(std::find(planned_slots_.begin(), planned_slots_.end(), slot) -
                           planned_slots_.begin());
    };
    // Members that keep to the last search's line need no new one: searching only when their
    // cell leaves it, or the player's changes, spares most searches.
    const bool on_line =
        key_ == key && std::all_of(candidates.begin(), candidates.end(), [&](const Candidate &c) {
            const auto &path = plan_.paths.at(planned(c.slot));
            return std::find(path.begin(), path.end(), c.vertex) != path.end();
        });
    if (!on_line) {
        const kinetra::PursuitGame game(n, window_->links(), window_->exits(),
                                        pursuit_rules(speeds, window_->capture()));
        plan_ = search_.search(game, game.start(*player_vertex, vertices), level, world.search_random());
        key_ = key;
        planned_slots_.clear();
        for (const auto &candidate : candidates)
            planned_slots_.push_back(candidate.slot);
    }

    PursuitGroup group{
        .slots = {}, .player_cell = *seen, .goals = {}, .depth = plan_.depth, .nodes = plan_.nodes};
    for (const auto &candidate : candidates) {
        group.slots.push_back(candidate.slot);
        // A member already in sight of the player's cell has nothing to search: it pursues as
        // today, and its sight soon ends the pursuit.
        if (plan_.depth == 0)
            continue;
        const auto goal = Grid::center_of(window_->cell(plan_.goals.at(planned(candidate.slot))));
        enemies[candidate.slot].pursuit_goal = goal;
        group.goals.push_back(goal);
        goals_set_ = true;
    }
    group_ = std::move(group);
}
} // namespace dotio
