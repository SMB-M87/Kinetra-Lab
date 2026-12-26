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
math::GridEntry first_cell(math::GridEntry center) {
    return {std::max(0, center.row - window_reach), std::max(0, center.column - window_reach)};
}
math::GridEntry last_cell(math::GridEntry center) {
    return {std::min(Grid::rows - 1, center.row + window_reach),
            std::min(Grid::columns - 1, center.column + window_reach)};
}

std::vector<PursuitMove> moves_of(const kinetra::PursuitGame &game, std::size_t step,
                                  std::span<const std::size_t> vertices) {
    std::vector<PursuitMove> moves;
    moves.reserve(vertices.size());
    std::size_t round = 1;
    for (const auto vertex : vertices) {
        moves.push_back({game.mover(step), round, vertex});
        round += game.closes_round(step) ? std::size_t{1} : std::size_t{0};
        step = (step + 1) % game.cycle_length();
    }
    return moves;
}
}

std::size_t rounds_to_goal(std::size_t depth) {
    return std::clamp<std::size_t>(depth, 1, goal_rounds);
}

std::uint32_t speed_quarters(float pursuer_speed, float player_speed) {
    if (!(player_speed > 0) || !std::isfinite(pursuer_speed))
        return kinetra::pursuit_equal_speed;
    const long quarters = std::lround(float(kinetra::pursuit_equal_speed) * pursuer_speed / player_speed);
    return std::uint32_t(std::clamp<long>(quarters, 1, long(kinetra::pursuit_max_speed)));
}

bool valid_weights(const kinetra::PursuitWeights &weights) {
    const auto in_range = [](kinetra::GameValue weight) {
        return weight >= 0 && weight <= most_pursuit_weight;
    };
    return in_range(weights.territory) && in_range(weights.exits) && in_range(weights.distance) &&
           weights.territory + weights.exits + weights.distance > 0;
}

kinetra::PursuitRules pursuit_rules(std::vector<std::uint32_t> speeds, kinetra::PursuitCapture capture,
                                    const kinetra::PursuitWeights &weights) {
    kinetra::PursuitRules rules;
    rules.pursuer_speeds = std::move(speeds);
    rules.capture = std::move(capture);
    rules.weights = weights;
    rules.distance_cap = pursuit_distance_cap;
    return rules;
}

SearchWindow::SearchWindow(const Grid &grid, math::GridEntry center)
    : grid_(&grid), center_(center), corner_(first_cell(center)), last_(last_cell(center)),
      revision_(grid.revision()), columns_(last_.column - corner_.column + 1) {
    const int rows = last_.row - corner_.row + 1;
    vertex_.assign(std::size_t(rows) * std::size_t(columns_), -1);
    for (int row = corner_.row; row <= last_.row; ++row)
        for (int column = corner_.column; column <= last_.column; ++column)
            if (grid.cell(row, column) == 0) {
                vertex_[std::size_t(row - corner_.row) * std::size_t(columns_) +
                        std::size_t(column - corner_.column)] = int(cells_.size());
                cells_.emplace_back(row, column);
            }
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

SearchWindow::SearchWindow(const Grid &grid, math::GridEntry center, std::uint64_t revision)
    : SearchWindow(grid, center) {
    revision_ = revision;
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
        sight_[b * n + a] = known;
    }
    return known == 1;
}

kinetra::PursuitCapture SearchWindow::capture() const {
    return [this](std::size_t pursuer, std::size_t evader) { return sees(pursuer, evader); };
}

NoisyPursuitGame::NoisyPursuitGame(const kinetra::PursuitGame &game,
                                   std::span<const std::array<int, cell_moves>> offsets,
                                   kinetra::GameValue reward_scale)
    : game_(&game), offsets_(offsets.begin(), offsets.end()), reward_scale_(reward_scale),
      keys_(std::size_t(2 * most_noise + 1) + (std::size_t{1} << kinetra::pursuit_max_pursuers)) {
    if (reward_scale < 1)
        throw std::invalid_argument("NoisyPursuitGame: reward scale " + std::to_string(reward_scale) +
                                    " is below 1");
    if (offsets_.size() != game.pursuer_count())
        throw std::invalid_argument("NoisyPursuitGame: " + std::to_string(offsets_.size()) +
                                    " rows of offsets for " + std::to_string(game.pursuer_count()) +
                                    " pursuers");
    for (const auto &row : offsets_)
        for (const int offset : row) {
            if (offset < -most_offset || offset > most_offset)
                throw std::invalid_argument("NoisyPursuitGame: offset " + std::to_string(offset) +
                                            " is beyond " + std::to_string(most_offset));
            quiet_ = quiet_ && offset == 0;
        }
}

bool NoisyPursuitGame::caught_by_move(const State &before, const kinetra::PursuitState &after,
                                      std::size_t who) const {
    if (who == 0 || before.capture != CaptureCheck::open)
        return game_->captured(after);
    const auto &capture = game_->rules().capture;
    const std::size_t pursuer = after.pursuers[who - 1];
    return capture ? capture(pursuer, after.evader) : pursuer == after.evader;
}

NoisyPursuitState NoisyPursuitGame::apply(const State &state, Move move) const {
    State next{game_->apply(state.inner, move), state.noise, state.moved};
    const std::size_t who = game_->mover(state.inner.step);
    next.capture = caught_by_move(state, next.inner, who) ? CaptureCheck::caught : CaptureCheck::open;
    if (who == 0)
        return next;
    const auto bit = std::uint8_t(1u << (who - 1));
    if ((state.moved & bit) != 0)
        return next;
    next.moved = std::uint8_t(state.moved | bit);
    if (quiet_)
        return next;
    const std::size_t from = state.inner.pursuers[who - 1];
    const auto linked = game_->neighbors(from);
    const std::size_t k =
        move == from ? 0
                     : 1 + std::size_t(std::lower_bound(linked.begin(), linked.end(), move) - linked.begin());
    next.noise += offsets_[who - 1].at(k);
    return next;
}

std::optional<kinetra::GameValue> NoisyPursuitGame::terminal_value(const State &state) const {
    if (state.capture == CaptureCheck::open)
        return std::nullopt;
    const auto value = game_->terminal_value(state.inner);
    return value ? std::optional<kinetra::GameValue>(*value + state.noise) : std::nullopt;
}

double NoisyPursuitGame::reward(kinetra::GameValue value) const {
    const kinetra::GameValue capture = game_->rules().capture_value;
    if (value < -capture / 2) {
        const kinetra::GameValue moves =
            std::clamp<kinetra::GameValue>(value + capture, 0, kinetra::GameValue(capture_horizon));
        return capture_reward * double(moves) / double(capture_horizon);
    }
    const kinetra::GameValue evaluation = std::clamp<kinetra::GameValue>(value, 0, reward_scale_);
    const double share = double(evaluation) / double(reward_scale_);
    return std::min(1.0, evaluation_reward + (1 - evaluation_reward) * share);
}

std::uint64_t NoisyPursuitGame::hash(const State &state) const {
    return game_->hash(state.inner) ^ keys_[std::size_t(state.noise + most_noise)] ^
           keys_[std::size_t(2 * most_noise + 1) + state.moved];
}

PursuitPlan PursuitSearch::search(const kinetra::PursuitGame &game, const kinetra::PursuitState &root,
                                  const StrengthLevel &level, std::mt19937 &noise) {
    if (level.group_size == 0)
        throw std::invalid_argument("PursuitSearch: a strength level without a group searches nothing");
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
    const bool tree = level.monte_carlo_from > 0 && game.pursuer_count() >= level.monte_carlo_from;
    if (tree) {
        const kinetra::GameValue scale = std::max<kinetra::GameValue>(1, 2 * game.evaluate(root));
        const NoisyPursuitGame noisy(game, offsets, scale);
        plan = monte_carlo(noisy, root, level.budget, noise);
    } else {
        const NoisyPursuitGame noisy(game, offsets);
        plan = alpha_beta(noisy, root, level.budget);
    }
    const std::size_t rounds = rounds_to_goal(plan.depth);
    auto state = root;
    plan.paths.resize(game.pursuer_count());
    for (std::size_t i = 0; i < game.pursuer_count(); ++i)
        plan.paths[i].push_back(root.pursuers[i]);
    for (const auto &move : plan.line) {
        if (move.round > rounds)
            break;
        state = game.apply(state, move.vertex);
        if (move.mover > 0)
            plan.paths[move.mover - 1].push_back(move.vertex);
    }
    plan.goals = pursuers(state);
    return plan;
}

PursuitPlan PursuitSearch::alpha_beta(const NoisyPursuitGame &game, const kinetra::PursuitState &root,
                                      std::uint64_t budget) {
    if (!search_ || search_->settings().node_budget != budget)
        search_.emplace(kinetra::AlphaBetaSettings{.max_depth = 64, .node_budget = budget, .table_bits = 16});
    const auto result = search_->search(game, NoisyPursuitState{.inner = root});
    PursuitPlan plan;
    plan.line = moves_of(game.inner(), root.step, result.principal_variation);
    plan.depth = result.depth;
    plan.value = result.value;
    plan.nodes = result.nodes;
    return plan;
}

PursuitPlan PursuitSearch::monte_carlo(const NoisyPursuitGame &game, const kinetra::PursuitState &root,
                                       std::uint64_t budget, std::mt19937 &random) {
    if (!tree_ || tree_->settings().iterations != budget)
        tree_.emplace(kinetra::MonteCarloSettings{.iterations = budget,
                                                  .playout_depth = playout_rounds,
                                                  .exploration = monte_carlo_exploration,
                                                  .reward_low = -1,
                                                  .reward_high = 1});
    const auto result = tree_->search(game, NoisyPursuitState{.inner = root}, random);
    PursuitPlan plan;
    const kinetra::PursuitGame &inner = game.inner();
    plan.line = moves_of(inner, root.step, result.principal_variation);
    plan.nodes = result.nodes;
    plan.monte_carlo = true;
    if (!plan.line.empty()) {
        const auto last = (root.step + plan.line.size() - 1) % inner.cycle_length();
        plan.depth = plan.line.back().round - (inner.closes_round(last) ? 0 : 1);
    }
    return plan;
}

void PursuitPlanner::clear_goals(Simulation &world) {
    if (!goals_set_)
        return;
    for (auto &enemy : world.get_enemies())
        if (enemy.is<Hunt>() == (party_ == PursuitParty::hunter))
            enemy.pursuit_goal.reset();
    goals_set_ = false;
}

void PursuitPlanner::join(const Grid &grid) {
    if (window_)
        window_.emplace(grid, window_->center(), window_->revision());
    ranking_.reset();
    search_ = {};
}

void PursuitPlanner::forget(Simulation &world) {
    ring_.clear();
    shift(world);
}

void PursuitPlanner::drop_plan() {
    ranking_.reset();
    key_.reset();
    plan_ = {};
    planned_slots_.clear();
}

void PursuitPlanner::shift(Simulation &world) {
    window_.reset();
    drop_plan();
    group_.reset();
    clear_goals(world);
}

std::size_t PursuitPlanner::planned(std::size_t slot) const {
    return std::size_t(std::find(planned_slots_.begin(), planned_slots_.end(), slot) -
                       planned_slots_.begin());
}

PursuitGroup PursuitPlanner::group_of(std::vector<std::size_t> slots, math::GridEntry player_cell) const {
    PursuitGroup group{.slots = std::move(slots),
                       .player_cell = player_cell,
                       .goals = {},
                       .depth = plan_.depth,
                       .nodes = plan_.nodes,
                       .monte_carlo = plan_.monte_carlo};
    if (!plan_.line.empty())
        for (const auto slot : group.slots)
            group.goals.push_back(Grid::center_of(window_->cell(plan_.goals.at(planned(slot)))));
    return group;
}

std::optional<ExpectedPursuit> PursuitPlanner::expected() const {
    if (!group_)
        return std::nullopt;
    const auto step = [this](std::size_t vertex, std::size_t round) {
        return PursuitStep{Grid::center_of(window_->cell(vertex)), round};
    };
    ExpectedPursuit result{.player = {{Grid::center_of(group_->player_cell), 0}},
                           .pursuers = {},
                           .goal_round = rounds_to_goal(plan_.depth)};
    for (std::size_t i = 0; i < planned_slots_.size(); ++i) {
        PursuitTrack track{
            .slot = planned_slots_[i], .generation = 0, .steps = {step(plan_.paths.at(i).front(), 0)}};
        for (std::size_t member = 0; member + 1 < key_->members.size(); member += identity_size)
            if (key_->members[member] == track.slot)
                track.generation = key_->members[member + 1];
        result.pursuers.push_back(std::move(track));
    }
    for (const auto &move : plan_.line) {
        auto &steps = move.mover == 0 ? result.player : result.pursuers.at(move.mover - 1).steps;
        steps.push_back(step(move.vertex, move.round));
    }
    return result;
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

StrengthLevel PursuitPlanner::level_in(const Simulation &world) const {
    if (override_)
        return *override_;
    const int strength = world.enemy_tuning().strength;
    if (party_ == PursuitParty::horde)
        return strength_levels.at(std::size_t(strength));
    return world.hunter() ? strength_levels.at(std::size_t(std::max(strength, hunter_strength)))
                          : strength_levels.front();
}

bool PursuitPlanner::searches_for(const Enemy &enemy) const {
    if (!enemy.is_active || enemy.frozen)
        return false;
    if (party_ == PursuitParty::hunter)
        return enemy.hunter() && !enemy.line_of_sight;
    return enemy.is<Pursue>() || (enemy.is<Kamikaze>() && !enemy.line_of_sight);
}

void PursuitPlanner::plan(Simulation &world) {
    const StrengthLevel level = level_in(world);
    if (level.group_size == 0) {
        if (goals_set_ || !ring_.empty())
            forget(world);
        return;
    }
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
        drop_plan();
    }
    const auto player_vertex = window_->vertex(*seen);
    if (!player_vertex)
        return;
    const std::size_t n = window_->vertex_count();

    struct Candidate {
        std::size_t distance, slot, vertex;
    };
    std::vector<Candidate> candidates;
    auto &enemies = world.get_enemies();
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
        const auto &enemy = enemies[slot];
        if (!searches_for(enemy))
            continue;
        const auto vertex = window_->vertex(Grid::cell_of(enemy.body.position));
        if (!vertex)
            continue;
        if (!ranking_) {
            kinetra::PursuitRules rules;
            rules.weights = {.territory = 0, .exits = 0, .distance = 1};
            rules.distance_cap = n;
            ranking_.emplace(n, window_->links(), window_->exits(), rules);
        }
        const std::array at{*vertex};
        const auto distance = std::size_t(ranking_->evaluate(ranking_->start(*player_vertex, at)));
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

    const auto &tuning = world.enemy_tuning();
    const float multiplier = world.difficulty_settings().movement_multiplier;
    const float player_speed = player.settling_speed(player.speed);
    std::vector<std::uint32_t> speeds;
    std::vector<std::size_t> vertices;
    std::vector<std::array<std::size_t, identity_size>> identities;
    for (const auto &candidate : candidates) {
        const auto &enemy = enemies[candidate.slot];
        const float force = enemy.is<Kamikaze>() ? tuning.kamikaze_force
                            : enemy.is<Hunt>()   ? tuning.hunt_force
                                                 : tuning.pursue_force;
        speeds.push_back(speed_quarters(enemy.settling_speed(force * multiplier), player_speed));
        vertices.push_back(candidate.vertex);
        identities.push_back({candidate.slot, std::size_t(enemy.generation()), speeds.back()});
    }
    std::sort(identities.begin(), identities.end());
    Key key{.player = *player_vertex, .members = {}, .level = level};
    for (const auto &identity : identities)
        key.members.insert(key.members.end(), identity.begin(), identity.end());
    const bool on_line =
        key_ == key && std::all_of(candidates.begin(), candidates.end(), [&](const Candidate &c) {
            const auto &path = plan_.paths.at(planned(c.slot));
            return std::find(path.begin(), path.end(), c.vertex) != path.end();
        });
    if (!on_line) {
        const auto game = ranking_->with_rules(pursuit_rules(speeds, window_->capture(), level.weights()));
        plan_ = search_.search(game, game.start(*player_vertex, vertices), level, world.search_random());
        key_ = key;
        planned_slots_.clear();
        for (const auto &candidate : candidates)
            planned_slots_.push_back(candidate.slot);
    }

    std::vector<std::size_t> slots;
    for (const auto &candidate : candidates)
        slots.push_back(candidate.slot);
    group_ = group_of(std::move(slots), *seen);
    for (std::size_t i = 0; i < group_->goals.size(); ++i) {
        enemies[group_->slots[i]].pursuit_goal = group_->goals[i];
        goals_set_ = true;
    }
}
}
