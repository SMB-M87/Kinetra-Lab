// The pursuit search of #248 (dotio/ai/pursuit_search.h): the window the search plays on, the
// search with its noise, alpha-beta and Monte Carlo tree search by group size and their rewards,
// the group and its goals, a level that overrides the strength's, and the enemies that cut the
// player off.
#include "dotio/ai/pursuit_search.h"
#include "dotio/application.h"
#include "dotio/testing/worlds.h"

#include <kinetra/simulation/game_search.h>
#include <kinetra/simulation/pursuit_game.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace dotio;
using namespace dotio::testing;

namespace {
/// The corner of the loop arena in the grid.
constexpr int top = 140, left = 140;

/// A loop of corridors: a top row and a bottom row eleven cells long, joined at both ends by a
/// column two cells high, around a wall. The player stands in the middle of the bottom row, so
/// the loop's two ends are its two ways out; the top row is out of its sight. Returns the world
/// at `strength` with the player there.
std::unique_ptr<Simulation> loop_world(int strength) {
    auto world = walled_world();
    carve(world->grid(), top, left, top, left + 10);         // top row
    carve(world->grid(), top + 2, left, top + 2, left + 10); // bottom row
    carve(world->grid(), top + 1, left, top + 1, left);      // left end
    carve(world->grid(), top + 1, left + 10, top + 1, left + 10);
    world->grid().set_cell(150, 150, 1); // walled_world()'s own cell, inside the search's window
    world->get_player().body.position = cell_center(top + 2, left + 5);
    world->enemy_tuning().strength = strength;
    return world;
}

/// Wakes `slot` at the center of cell (row, column), pursuing the player.
Enemy &pursuer(Simulation &world, std::size_t slot, int row, int column) {
    auto &enemy = wake(world, slot, cell_center(row, column));
    enemy.reset();
    enemy.body.position = cell_center(row, column);
    enemy.target = world.get_player().body.position;
    enter(enemy, AiState::pursue);
    return enemy;
}

/// The end of the loop each of the enemies in `slots` passes first on its way down to the
/// player, -1 for the left and +1 for the right, within `updates` updates; 0 for one that
/// passes neither.
std::vector<int> ends_taken(Simulation &world, const std::vector<std::size_t> &slots, int updates) {
    std::vector<int> ends(slots.size(), 0);
    for (int update = 0; update < updates; ++update) {
        if (update % 3 == 2)
            decision_tick(world);
        enemy_update(world);
        for (std::size_t i = 0; i < slots.size(); ++i) {
            const auto cell = Grid::cell_of(world.get_enemies()[slots[i]].body.position);
            if (ends[i] == 0 && cell.row == top + 1)
                ends[i] = cell.column == left ? -1 : cell.column == left + 10 ? 1 : 0;
        }
    }
    return ends;
}
} // namespace

TEST_CASE("speeds count in quarters of the player's, within the pursuit game's range") {
    CHECK(speed_quarters(3.74f, 4.f) == kinetra::pursuit_equal_speed);
    CHECK(speed_quarters(8.f, 4.f) == 8);
    CHECK(speed_quarters(2.9f, 4.f) == 3);
    CHECK(speed_quarters(0.01f, 4.f) == 1);
    CHECK(speed_quarters(400.f, 4.f) == kinetra::pursuit_max_speed);
    CHECK(speed_quarters(3.f, 0.f) == kinetra::pursuit_equal_speed);
}

TEST_CASE("the search window is the free cells around a cell, linked as routes link them, with sight between "
          "centers") {
    auto world = loop_world(0);
    const auto &grid = world->grid();
    const SearchWindow window(grid, {top + 2, left + 5});
    // The loop: two rows of eleven cells and the two cells between them.
    CHECK(window.vertex_count() == 24);
    CHECK_FALSE(window.vertex({top + 1, left + 5}));
    const auto end = *window.vertex({top + 1, left});
    const auto corner = *window.vertex({top, left});
    const auto beside = *window.vertex({top, left + 1});
    // A diagonal needs both cells beside it free: none links the end to the top row's second cell.
    std::set<std::pair<std::size_t, std::size_t>> links;
    for (const auto &link : window.links())
        links.insert({std::min(link.from, link.to), std::max(link.from, link.to)});
    CHECK(links.contains({std::min(end, corner), std::max(end, corner)}));
    CHECK_FALSE(links.contains({std::min(end, beside), std::max(end, beside)}));
    CHECK(links.size() == 24); // A ring of 24 cells.
    // The window reaches window_reach cells around its center; the walled loop has no free
    // cell on that border, so no exit.
    CHECK(window.exits().empty());
    // Sight between cell centers, as the grid's own test, both ways.
    const auto player = *window.vertex({top + 2, left + 5});
    const auto bottom_end = *window.vertex({top + 2, left});
    CHECK(window.sees(player, bottom_end));
    CHECK(window.sees(bottom_end, player));
    CHECK_FALSE(window.sees(player, beside));
    CHECK_FALSE(window.sees(beside, player));
    CHECK(window.capture()(player, bottom_end));
    // A wall written anywhere asks for a new window, as a center elsewhere does.
    CHECK(window.matches(grid, {top + 2, left + 5}));
    CHECK_FALSE(window.matches(grid, {top + 2, left + 6}));
    world->grid().set_cell(top, left + 3, 1);
    CHECK_FALSE(window.matches(world->grid(), {top + 2, left + 5}));
}

TEST_CASE("a search without noise is plain alpha-beta, and its draws are a fixed number per search") {
    auto world = loop_world(0);
    const SearchWindow window(world->grid(), {top + 2, left + 5});
    const std::vector<std::uint32_t> speeds(2, kinetra::pursuit_equal_speed);
    const kinetra::PursuitGame game(window.vertex_count(), window.links(), window.exits(),
                                    pursuit_rules(speeds, window.capture()));
    const std::array pursuers{*window.vertex({top, left + 3}), *window.vertex({top, left + 4})};
    const auto root = game.start(*window.vertex({top + 2, left + 5}), pursuers);
    const auto &level = strength_levels[2];
    REQUIRE(level.noise == 0);
    std::mt19937 noise(7), untouched(7);
    PursuitSearch search;
    const auto plan = search.search(game, root, level, noise);
    CHECK_MESSAGE(noise == untouched, "a level without noise draws nothing");
    // Plain alpha-beta to the same depth: the same value and the same best move.
    REQUIRE(plan.depth >= 1);
    const auto plain = kinetra::alpha_beta_search(
        game, root, {.max_depth = plan.depth, .node_budget = 1'000'000, .table_bits = 16});
    REQUIRE(plain.depth == plan.depth);
    CHECK(plan.value == plain.value);
    REQUIRE_FALSE(plan.line.empty());
    CHECK(plan.line.front() == plain.principal_variation.front());
    REQUIRE(plan.goals.size() == 2);
    // The same search again gives the same plan; a noisy level draws two values per pursuer and
    // move, whatever the position.
    CHECK(PursuitSearch{}.search(game, root, level, noise).line == plan.line);
    std::mt19937 noisy(7), counted(7);
    PursuitSearch{}.search(game, root, strength_levels[1], noisy);
    counted.discard(std::size_t{2} * 2 * cell_moves); // Two pursuers, two draws per move.
    CHECK(noisy == counted);
    CHECK_THROWS_AS(search.search(game, root, strength_levels[0], noise), std::invalid_argument);
}

TEST_CASE("a group of three searches by Monte Carlo tree search from level 3, a smaller one by alpha-beta") {
    auto world = loop_world(0);
    const SearchWindow window(world->grid(), {top + 2, left + 5});
    const auto game_of = [&](std::size_t pursuers) {
        return kinetra::PursuitGame(
            window.vertex_count(), window.links(), window.exits(),
            pursuit_rules(std::vector<std::uint32_t>(pursuers, kinetra::pursuit_equal_speed),
                          window.capture()));
    };
    const std::size_t player = *window.vertex({top + 2, left + 5});
    const std::array three{*window.vertex({top, left + 1}), *window.vertex({top, left + 5}),
                           *window.vertex({top, left + 9})};
    const auto group = game_of(3);
    const auto root = group.start(player, three);
    const auto &level = strength_levels[3];
    REQUIRE(level.group_size == 3);
    REQUIRE(level.monte_carlo_from == 3);
    std::mt19937 random(11), untouched(11);
    const auto plan = PursuitSearch{}.search(group, root, level, random);
    CHECK(plan.monte_carlo);
    CHECK_MESSAGE(random == untouched, "greedy playouts and no noise draw nothing");
    CHECK(plan.nodes >= 2);
    CHECK(plan.nodes <= level.budget + 1);
    REQUIRE_FALSE(plan.line.empty());
    REQUIRE(plan.goals.size() == 3);
    REQUIRE(plan.paths.size() == 3);
    // Each path starts on its pursuer's cell and ends on its goal, one move at a time.
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(plan.paths[i].front() == three[i]);
        CHECK(plan.paths[i].back() == plan.goals[i]);
    }
    // The same search again, in a fresh object, gives the same plan.
    const auto again = PursuitSearch{}.search(group, root, level, random);
    CHECK(again.line == plan.line);
    CHECK(again.goals == plan.goals);
    CHECK(again.nodes == plan.nodes);

    // Two pursuers at level 3 search by alpha-beta with the level's budget.
    const auto pair = game_of(2);
    const std::array two{three[0], three[1]};
    const auto pair_plan = PursuitSearch{}.search(pair, pair.start(player, two), level, random);
    CHECK_FALSE(pair_plan.monte_carlo);
    CHECK(pair_plan.depth >= 1);
    // A level without a tree searches three by alpha-beta too.
    auto alpha_beta = level;
    alpha_beta.monte_carlo_from = 0;
    CHECK_FALSE(PursuitSearch{}.search(group, root, alpha_beta, random).monte_carlo);
}

TEST_CASE("a value's reward ranks captures below every position that goes on, within [0, 1]") {
    auto world = loop_world(0);
    const SearchWindow window(world->grid(), {top + 2, left + 5});
    const kinetra::PursuitGame game(window.vertex_count(), window.links(), window.exits(),
                                    pursuit_rules({kinetra::pursuit_equal_speed}, window.capture()));
    const std::array<std::array<int, cell_moves>, 1> rows{};
    const kinetra::GameValue scale = 96;
    const NoisyPursuitGame noisy(game, rows, scale);
    const kinetra::GameValue capture = game.rules().capture_value;
    // Captures: sooner is lower, capped at the horizon, all below an evaluation of zero.
    CHECK(noisy.reward(-capture) == 0);
    CHECK(noisy.reward(-capture + 1) < noisy.reward(-capture + 2));
    CHECK(noisy.reward(-capture + kinetra::GameValue(NoisyPursuitGame::capture_horizon)) ==
          NoisyPursuitGame::capture_reward);
    CHECK(noisy.reward(-capture + 1000) == NoisyPursuitGame::capture_reward);
    CHECK(NoisyPursuitGame::capture_reward < noisy.reward(0));
    // Evaluations: from evaluation_reward at zero up to exactly 1 at the scale and beyond, where
    // the arithmetic in another order rounded past 1.
    CHECK(noisy.reward(0) == NoisyPursuitGame::evaluation_reward);
    CHECK(noisy.reward(-5) == NoisyPursuitGame::evaluation_reward);
    CHECK(noisy.reward(48) < noisy.reward(49));
    CHECK(noisy.reward(scale) == 1.0);
    CHECK(noisy.reward(scale * 10) == 1.0);
    for (kinetra::GameValue value = 0; value <= scale; ++value) {
        CHECK(noisy.reward(value) >= 0);
        CHECK(noisy.reward(value) <= 1);
    }
    CHECK(noisy.playout_move(NoisyPursuitState{}, {3, 1, 2}) == 0);
    CHECK_THROWS_AS(NoisyPursuitGame(game, rows, 0), std::invalid_argument);
}

TEST_CASE("noise moves the value of a pursuer's first move and nothing else") {
    auto world = loop_world(0);
    const SearchWindow window(world->grid(), {top + 2, left + 5});
    const kinetra::PursuitGame game(window.vertex_count(), window.links(), window.exits(),
                                    pursuit_rules({kinetra::pursuit_equal_speed}, window.capture()));
    const std::array at{*window.vertex({top, left + 3})};
    const auto root = game.start(*window.vertex({top + 2, left + 5}), at);
    std::array<int, cell_moves> row{};
    for (std::size_t k = 0; k < cell_moves; ++k)
        row[k] = int(k) - 4;
    const std::array<std::array<int, cell_moves>, 1> rows{row};
    const NoisyPursuitGame noisy(game, rows);
    // The evader stays, then the pursuer steps to its first linked vertex: offset 1 - 4.
    auto state = noisy.apply(NoisyPursuitState{.inner = root}, root.evader);
    const auto first = game.neighbors(at[0]).front();
    state = noisy.apply(state, first);
    CHECK(state.noise == -3);
    CHECK(noisy.evaluate(state) == game.evaluate(state.inner) - 3);
    // Its second move draws nothing more.
    state = noisy.apply(noisy.apply(state, state.inner.evader), at[0]);
    CHECK(state.noise == -3);
    CHECK(noisy.hash(state) != game.hash(state.inner));
    const std::array<std::array<int, cell_moves>, 1> too_large{std::array<int, cell_moves>{9}};
    CHECK_THROWS_AS(NoisyPursuitGame(game, too_large), std::invalid_argument);
    CHECK_THROWS_AS(NoisyPursuitGame(game, std::span<const std::array<int, cell_moves>>{}),
                    std::invalid_argument);
}

TEST_CASE("at level 0 the planner does nothing, and the original game's pursuit runs") {
    auto world = loop_world(0);
    auto &enemy = pursuer(*world, 0, top, left + 3);
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    CHECK_FALSE(enemy.pursuit_goal);
}

TEST_CASE(
    "the group is the nearest pursuers without sight by route distance, ties by slot, and each gets a goal") {
    auto world = loop_world(2);
    auto &far = pursuer(*world, 0, top, left + 5);
    auto &near = pursuer(*world, 1, top, left + 3);
    auto &tied = pursuer(*world, 2, top, left + 7);
    auto &wanderer = wake(*world, 3, cell_center(top, left + 1));
    wanderer.reset();
    wanderer.body.position = cell_center(top, left + 1);
    world->plan_pursuits();
    const auto &group = world->pursuit_group();
    REQUIRE(group);
    // Route distances to (top + 2, left + 5): slots 1 and 2 ten moves, by the left end and by
    // the right one, slot 0 twelve; the wanderer is no candidate.
    CHECK(group->slots == std::vector<std::size_t>{1, 2});
    CHECK(group->player_cell == math::GridEntry{top + 2, left + 5});
    CHECK(group->depth >= 1);
    CHECK(near.pursuit_goal);
    CHECK(tied.pursuit_goal);
    CHECK_FALSE(far.pursuit_goal);
    CHECK_FALSE(wanderer.pursuit_goal);
    // A kamikaze without sight joins; one in sight does not.
    enter(far, AiState::kamikaze);
    far.body.position = cell_center(top, left + 3);
    world->plan_pursuits();
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{0, 1});
    far.line_of_sight = true;
    world->plan_pursuits();
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{1, 2});
    // Back to level 0, and after a respawn, no enemy keeps a goal.
    world->enemy_tuning().strength = 0;
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    CHECK_FALSE(near.pursuit_goal);
    world->enemy_tuning().strength = 2;
    world->plan_pursuits();
    CHECK(near.pursuit_goal);
    world->reset();
    CHECK_FALSE(near.pursuit_goal);
    CHECK_FALSE(world->pursuit_group());
}

TEST_CASE("a group keeps its search while no cell changes, and the player it sees is a reaction time old") {
    auto world = loop_world(1);
    pursuer(*world, 0, top, left + 2);
    world->plan_pursuits();
    const auto first = world->pursuit_group();
    REQUIRE(first);
    world->plan_pursuits();
    CHECK(world->pursuit_group()->goals == first->goals);
    // Level 1 sees the player two decision ticks late.
    REQUIRE(strength_levels[1].reaction_decisions == 2);
    world->get_player().body.position = cell_center(top + 2, left + 6);
    world->plan_pursuits();
    CHECK(world->pursuit_group()->player_cell == math::GridEntry{top + 2, left + 5});
    world->plan_pursuits();
    CHECK(world->pursuit_group()->player_cell == math::GridEntry{top + 2, left + 5});
    world->plan_pursuits();
    CHECK(world->pursuit_group()->player_cell == math::GridEntry{top + 2, left + 6});
}

TEST_CASE(
    "at level 3 three pursuers form one group that searches by tree search, unless a level overrides it") {
    auto world = loop_world(3);
    pursuer(*world, 0, top, left + 1);
    pursuer(*world, 1, top, left + 5);
    pursuer(*world, 2, top, left + 9);
    world->plan_pursuits();
    const auto &group = world->pursuit_group();
    REQUIRE(group);
    CHECK(group->slots.size() == 3);
    CHECK(group->monte_carlo);
    CHECK(group->goals.size() == 3);
    for (std::size_t slot = 0; slot < 3; ++slot)
        CHECK(world->get_enemies()[slot].pursuit_goal);
    // An experiment's level replaces the strength's: here level 3 by alpha-beta alone.
    auto alpha_beta = strength_levels[3];
    alpha_beta.monte_carlo_from = 0;
    world->override_strength_level(alpha_beta);
    world->plan_pursuits();
    REQUIRE(world->pursuit_group());
    CHECK_FALSE(world->pursuit_group()->monte_carlo);
    CHECK(world->pursuit_group()->slots.size() == 3);
    // A level without a group plans nothing, whatever the strength.
    world->override_strength_level(strength_levels[0]);
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    CHECK_FALSE(world->get_enemies()[0].pursuit_goal);
    world->override_strength_level(std::nullopt);
    world->plan_pursuits();
    CHECK(world->pursuit_group());
}

TEST_CASE("two pursuers at level 2 cut the player off around a loop where level 0 queues them on one side") {
    // Both start on the top row left of the middle, out of the player's sight: the left end is
    // the shorter way down for both.
    const auto ends = [](int strength) {
        auto world = loop_world(strength);
        pursuer(*world, 0, top, left + 3);
        pursuer(*world, 1, top, left + 4);
        return ends_taken(*world, {0, 1}, 600);
    };
    CHECK(ends(0) == std::vector<int>{-1, -1});
    const auto searched = ends(2);
    CAPTURE(searched[0]);
    CAPTURE(searched[1]);
    CHECK(std::set<int>(searched.begin(), searched.end()) == std::set<int>{-1, 1});
}

TEST_CASE("strength is validated and the inspector shows the group and the goal") {
    EnemyTuning tuning;
    for (int strength = 0; strength <= max_strength; ++strength) {
        tuning.strength = strength;
        CHECK_NOTHROW(validate(tuning));
    }
    tuning.strength = -1;
    CHECK_THROWS_AS(validate(tuning), std::invalid_argument);
    tuning.strength = max_strength + 1;
    CHECK_THROWS_AS(validate(tuning), std::invalid_argument);

    Application application(42);
    auto &world = application.simulation();
    world.grid().fill(1);
    carve(world.grid(), top, left, top, left + 10);
    carve(world.grid(), top + 2, left, top + 2, left + 10);
    carve(world.grid(), top + 1, left, top + 1, left);
    carve(world.grid(), top + 1, left + 10, top + 1, left + 10);
    world.get_player().body.position = cell_center(top + 2, left + 5);
    world.enemy_tuning().strength = 2;
    auto &enemy = pursuer(world, 0, top, left + 3);
    world.plan_pursuits();
    REQUIRE(enemy.pursuit_goal);
    const auto snapshot = application.inspect_enemy(0, enemy.generation());
    REQUIRE(snapshot);
    const auto &search = snapshot->groups.back();
    CHECK(search.heading == "SEARCH");
    const auto row = [&](const std::string &label) {
        for (const auto &r : search.rows)
            if (r.label == label)
                return r.value;
        return std::string("missing");
    };
    CHECK(row("STRENGTH") == "2");
    CHECK(row("GROUP") == "0");
    CHECK(row("MEMBER") == "YES");
    CHECK(row("PURSUIT GOAL") != "NONE");
    CHECK(row("METHOD") == "ALPHA-BETA");
    CHECK(row("DEPTH").ends_with(" ROUNDS"));
    world.enemy_tuning().strength = 0;
    world.plan_pursuits();
    const auto plain = application.inspect_enemy(0, enemy.generation());
    REQUIRE(plain);
    const auto &rows = plain->groups.back().rows;
    CHECK(std::find_if(rows.begin(), rows.end(), [](const auto &r) { return r.label == "DEPTH"; }) ==
          rows.end());
}
