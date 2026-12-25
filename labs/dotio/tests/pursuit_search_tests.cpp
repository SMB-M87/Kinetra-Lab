#include "dotio/ai/pursuit_search.h"
#include "dotio/application.h"
#include "dotio/testing/worlds.h"

#include <kinetra/simulation/game_search.h>
#include <kinetra/simulation/pursuit_game.h>
#include <kinetra/simulation/random.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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
constexpr int top = 140, left = 140;

std::unique_ptr<Simulation> loop_world(int strength) {
    auto world = walled_world();
    carve(world->grid(), top, left, top, left + 10);
    carve(world->grid(), top + 2, left, top + 2, left + 10);
    carve(world->grid(), top + 1, left, top + 1, left);
    carve(world->grid(), top + 1, left + 10, top + 1, left + 10);
    world->grid().set_cell(150, 150, 1);
    world->get_player().body.position = cell_center(top + 2, left + 5);
    world->enemy_tuning().strength = strength;
    return world;
}

Enemy &pursuer(Simulation &world, std::size_t slot, int row, int column) {
    auto &enemy = wake(world, slot, cell_center(row, column));
    enemy.reset();
    enemy.body.position = cell_center(row, column);
    enemy.target = world.get_player().body.position;
    enter(enemy, AiState::pursue);
    return enemy;
}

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
}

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
    CHECK(window.vertex_count() == 24);
    CHECK_FALSE(window.vertex({top + 1, left + 5}));
    const auto end = *window.vertex({top + 1, left});
    const auto corner = *window.vertex({top, left});
    const auto beside = *window.vertex({top, left + 1});
    std::set<std::pair<std::size_t, std::size_t>> links;
    for (const auto &link : window.links())
        links.insert({std::min(link.from, link.to), std::max(link.from, link.to)});
    CHECK(links.contains({std::min(end, corner), std::max(end, corner)}));
    CHECK_FALSE(links.contains({std::min(end, beside), std::max(end, beside)}));
    CHECK(links.size() == 24);
    CHECK(window.exits().empty());
    const auto player = *window.vertex({top + 2, left + 5});
    const auto bottom_end = *window.vertex({top + 2, left});
    CHECK(window.sees(player, bottom_end));
    CHECK(window.sees(bottom_end, player));
    CHECK_FALSE(window.sees(player, beside));
    CHECK_FALSE(window.sees(beside, player));
    CHECK(window.capture()(player, bottom_end));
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
    REQUIRE(plan.depth >= 1);
    const auto plain = kinetra::alpha_beta_search(
        game, root, {.max_depth = plan.depth, .node_budget = 1'000'000, .table_bits = 16});
    REQUIRE(plain.depth == plan.depth);
    CHECK(plan.value == plain.value);
    REQUIRE_FALSE(plan.line.empty());
    CHECK(plan.line.front().vertex == plain.principal_variation.front());
    REQUIRE(plan.goals.size() == 2);
    CHECK(PursuitSearch{}.search(game, root, level, noise).line == plan.line);
    std::mt19937 noisy(7), counted(7);
    PursuitSearch{}.search(game, root, strength_levels[1], noisy);
    counted.discard(std::size_t{2} * 2 * cell_moves);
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
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(plan.paths[i].front() == three[i]);
        CHECK(plan.paths[i].back() == plan.goals[i]);
    }
    const auto again = PursuitSearch{}.search(group, root, level, random);
    CHECK(again.line == plan.line);
    CHECK(again.goals == plan.goals);
    CHECK(again.nodes == plan.nodes);

    const auto pair = game_of(2);
    const std::array two{three[0], three[1]};
    const auto pair_plan = PursuitSearch{}.search(pair, pair.start(player, two), level, random);
    CHECK_FALSE(pair_plan.monte_carlo);
    CHECK(pair_plan.depth >= 1);
    auto alpha_beta = level;
    alpha_beta.monte_carlo_from = 0;
    CHECK_FALSE(PursuitSearch{}.search(group, root, alpha_beta, random).monte_carlo);
}

TEST_CASE("weights are whole numbers from 0 to 1000, not all 0, and every level starts on today's (#248)") {
    CHECK(valid_weights(pursuit_weights));
    CHECK(valid_weights({.territory = 1, .exits = 0, .distance = 0}));
    CHECK(valid_weights({.territory = 1000, .exits = 1000, .distance = 1000}));
    CHECK_FALSE(valid_weights({.territory = 0, .exits = 0, .distance = 0}));
    CHECK_FALSE(valid_weights({.territory = -1, .exits = 0, .distance = 8}));
    CHECK_FALSE(valid_weights({.territory = 0, .exits = 1001, .distance = 8}));
    CHECK_FALSE(valid_weights({.territory = 0, .exits = 0, .distance = 1001}));
    for (const auto &level : strength_levels) {
        CHECK(level.weights().territory == pursuit_weights.territory);
        CHECK(level.weights().exits == pursuit_weights.exits);
        CHECK(level.weights().distance == pursuit_weights.distance);
    }
}

TEST_CASE("the group searches with its level's weights, and new weights search again (#248)") {
    auto world = loop_world(2);
    carve(world->grid(), top - 6, left + 2, top, left + 2);
    const math::GridEntry player{top + 2, left + 4};
    world->get_player().body.position = cell_center(player.row, player.column);
    pursuer(*world, 0, top, left + 1);
    pursuer(*world, 1, top, left + 3);
    const SearchWindow window(world->grid(), player);
    const std::array pursuers{*window.vertex({top, left + 1}), *window.vertex({top, left + 3})};
    const auto searched = [&](const StrengthLevel &level) {
        world->override_strength_level(level);
        world->plan_pursuits();
        REQUIRE(world->pursuit_group());
        const auto &tuning = world->enemy_tuning();
        const auto &enemy = world->get_enemies()[0];
        const auto speed = speed_quarters(
            enemy.settling_speed(tuning.pursue_force * world->difficulty_settings().movement_multiplier),
            world->get_player().settling_speed(world->get_player().speed));
        const kinetra::PursuitGame game(window.vertex_count(), window.links(), window.exits(),
                                        pursuit_rules({speed, speed}, window.capture(), level.weights()));
        std::mt19937 noise(1);
        const auto plan =
            PursuitSearch{}.search(game, game.start(*window.vertex(player), pursuers), level, noise);
        CHECK(world->pursuit_group()->nodes == plan.nodes);
        CHECK(world->pursuit_group()->depth == plan.depth);
        CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{0, 1});
        std::vector<kinetra::Vec2> goals;
        for (const auto goal : plan.goals)
            goals.push_back(Grid::center_of(window.cell(goal)));
        CHECK(world->pursuit_group()->goals == goals);
        return world->pursuit_group()->goals;
    };
    auto level = strength_levels[2];
    const auto today = searched(level);
    level.set_weights({.territory = 4, .exits = 16, .distance = 1});
    CHECK(searched(level) != today);
    CHECK(searched(strength_levels[2]) == today);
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
    CHECK(noisy.reward(-capture) == 0);
    CHECK(noisy.reward(-capture + 1) < noisy.reward(-capture + 2));
    CHECK(noisy.reward(-capture + kinetra::GameValue(NoisyPursuitGame::capture_horizon)) ==
          NoisyPursuitGame::capture_reward);
    CHECK(noisy.reward(-capture + 1000) == NoisyPursuitGame::capture_reward);
    CHECK(NoisyPursuitGame::capture_reward < noisy.reward(0));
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
    auto state = noisy.apply(NoisyPursuitState{.inner = root}, root.evader);
    const auto first = game.neighbors(at[0]).front();
    state = noisy.apply(state, first);
    CHECK(state.noise == -3);
    CHECK(noisy.evaluate(state) == game.evaluate(state.inner) - 3);
    state = noisy.apply(noisy.apply(state, state.inner.evader), at[0]);
    CHECK(state.noise == -3);
    CHECK(noisy.hash(state) != game.hash(state.inner));
    const std::array<std::array<int, cell_moves>, 1> too_large{std::array<int, cell_moves>{9}};
    CHECK_THROWS_AS(NoisyPursuitGame(game, too_large), std::invalid_argument);
    CHECK_THROWS_AS(NoisyPursuitGame(game, std::span<const std::array<int, cell_moves>>{}),
                    std::invalid_argument);
}

TEST_CASE("a capture found by the last move alone is the capture the whole position shows") {
    auto world = loop_world(0);
    const SearchWindow window(world->grid(), {top + 2, left + 5});
    const auto evader = *window.vertex({top + 2, left + 5});
    const std::array at{*window.vertex({top, left + 3}), *window.vertex({top, left + 4})};
    std::mt19937 random(7);
    for (const bool sight : {true, false}) {
        const std::vector<std::uint32_t> speeds{kinetra::pursuit_equal_speed, kinetra::pursuit_max_speed};
        const kinetra::PursuitGame game(
            window.vertex_count(), window.links(), window.exits(),
            pursuit_rules(speeds, sight ? window.capture() : kinetra::PursuitCapture{}));
        const std::array<std::array<int, cell_moves>, 2> rows{};
        const NoisyPursuitGame noisy(game, rows);
        int caught = 0, open = 0;
        for (int play = 0; play < 40; ++play) {
            NoisyPursuitState state{.inner = game.start(evader, at)};
            for (int step = 0; step < 60 && !noisy.terminal_value(state); ++step) {
                std::vector<std::size_t> moves;
                noisy.moves(state, moves);
                const auto pick = std::size_t(kinetra::uniform_index(random, int(moves.size())));
                state = noisy.apply(state, moves.at(pick));
                REQUIRE(noisy.terminal_value(state) == game.terminal_value(state.inner));
                ++(game.captured(state.inner) ? caught : open);
            }
        }
        CHECK(caught > 0);
        CHECK(open > 0);
    }
}

TEST_CASE("the noisy game ends where the pursuit game ends, from any position and past a capture") {
    constexpr std::size_t ring = 12;
    std::vector<kinetra::DirectedEdge> links;
    for (std::size_t v = 0; v < ring; ++v)
        links.push_back({v, (v + 1) % ring});
    links.push_back({0, 6});
    links.push_back({3, 9});
    std::mt19937 random(1543);
    const auto draw = [&](std::size_t count) {
        return std::size_t(kinetra::uniform_index(random, int(count)));
    };
    std::array<std::array<bool, ring>, ring> catches{};
    for (auto &row : catches)
        for (bool &caught : row)
            caught = draw(6) == 0;
    const kinetra::PursuitCapture one_way = [&](std::size_t pursuer, std::size_t evader) {
        return catches.at(pursuer).at(evader);
    };
    for (const auto &capture : {one_way, kinetra::PursuitCapture{}}) {
        const kinetra::PursuitGame game(ring, links, {}, pursuit_rules({4, 16, 2, 8}, capture));
        std::array<std::array<int, cell_moves>, 4> rows{};
        for (std::size_t who = 0; who < rows.size(); ++who)
            for (std::size_t k = 0; k < cell_moves; ++k)
                rows[who][k] = int(who + k) - 5;
        const NoisyPursuitGame noisy(game, rows);
        int caught_by_another = 0, escaped = 0;
        for (int play = 0; play < 100; ++play) {
            const std::array at{draw(ring), draw(ring), draw(ring), draw(ring)};
            NoisyPursuitState state{.inner = game.start(draw(ring), at)};
            state.inner.step = draw(game.cycle_length());
            kinetra::GameValue noise = 0;
            std::array<bool, 4> moved{};
            for (int step = 0; step < 100; ++step) {
                const bool was_captured = game.captured(state.inner);
                const std::size_t who = game.mover(state.inner.step);
                std::vector<std::size_t> moves;
                noisy.moves(state, moves);
                const auto move = moves.at(draw(moves.size()));
                if (who > 0 && !moved.at(who - 1)) {
                    moved.at(who - 1) = true;
                    const auto from = state.inner.pursuers.at(who - 1);
                    const auto linked = game.neighbors(from);
                    const auto rank = std::find(linked.begin(), linked.end(), move) - linked.begin();
                    noise += rows.at(who - 1).at(move == from ? 0 : std::size_t(rank) + 1);
                }
                state = noisy.apply(state, move);
                const auto ends = game.terminal_value(state.inner);
                const auto expected = ends ? std::optional(*ends + noise) : std::nullopt;
                REQUIRE(noisy.terminal_value(state) == expected);
                REQUIRE(noisy.evaluate(state) == game.evaluate(state.inner) + noise);
                escaped += was_captured && !ends ? 1 : 0;
                if (who > 0 && ends) {
                    const auto pursuer = state.inner.pursuers.at(who - 1);
                    const bool by_mover =
                        capture ? capture(pursuer, state.inner.evader) : pursuer == state.inner.evader;
                    caught_by_another += by_mover ? 0 : 1;
                }
            }
        }
        CHECK(caught_by_another > 0);
        CHECK(escaped > 0);
    }
}

TEST_CASE("one offset among zeros still moves the value of the move it belongs to") {
    const std::vector<kinetra::DirectedEdge> links{{0, 1}, {1, 2}, {2, 3}, {3, 4}};
    const kinetra::PursuitGame game(5, links, {}, pursuit_rules({4, 4}, {}));
    const std::array at{std::size_t{2}, std::size_t{3}};
    const std::array<std::array<std::size_t, 3>, 2> reached{{{2, 1, 3}, {3, 2, 4}}};
    for (std::size_t who = 0; who < 2; ++who)
        for (std::size_t k = 0; k < 3; ++k) {
            CAPTURE(who);
            CAPTURE(k);
            std::array<std::array<int, cell_moves>, 2> rows{};
            rows.at(who).at(k) = 5;
            const NoisyPursuitGame noisy(game, rows);
            NoisyPursuitState state{.inner = game.start(0, at)};
            state = noisy.apply(state, 0);
            for (std::size_t mover = 0; mover < 2; ++mover)
                state = noisy.apply(state, mover == who ? reached.at(who).at(k) : at.at(mover));
            CHECK(noisy.evaluate(state) == game.evaluate(state.inner) + 5);
        }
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
    CHECK(group->slots == std::vector<std::size_t>{1, 2});
    CHECK(group->player_cell == math::GridEntry{top + 2, left + 5});
    CHECK(group->depth >= 1);
    CHECK(near.pursuit_goal);
    CHECK(tied.pursuit_goal);
    CHECK_FALSE(far.pursuit_goal);
    CHECK_FALSE(wanderer.pursuit_goal);
    enter(far, AiState::kamikaze);
    far.body.position = cell_center(top, left + 3);
    world->plan_pursuits();
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{0, 1});
    far.line_of_sight = true;
    world->plan_pursuits();
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{1, 2});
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

TEST_CASE("pursuers that arrive after the walls changed are ranked by the routes that are there now") {
    auto world = loop_world(2);
    const auto arrive = [&] {
        pursuer(*world, 0, top, left + 1);
        pursuer(*world, 1, top, left + 7);
        pursuer(*world, 2, top, left + 6);
    };
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    arrive();
    world->plan_pursuits();
    REQUIRE(world->pursuit_group());
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{0, 1});

    for (std::size_t slot = 0; slot < 3; ++slot)
        enter(world->get_enemies()[slot], AiState::wander);
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    world->grid().set_cell(top + 1, left, 1);
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    arrive();
    world->plan_pursuits();
    REQUIRE(world->pursuit_group());
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{1, 2});
    CHECK(world->pursuit_group()->goals.size() == 2);
    CHECK_FALSE(world->get_enemies()[0].pursuit_goal);
}

TEST_CASE("a group keeps its search while no cell changes, and the player it sees is a reaction time old") {
    auto world = loop_world(1);
    pursuer(*world, 0, top, left + 2);
    world->plan_pursuits();
    const auto first = world->pursuit_group();
    REQUIRE(first);
    world->plan_pursuits();
    CHECK(world->pursuit_group()->goals == first->goals);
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
    auto alpha_beta = strength_levels[3];
    alpha_beta.monte_carlo_from = 0;
    world->override_strength_level(alpha_beta);
    world->plan_pursuits();
    REQUIRE(world->pursuit_group());
    CHECK_FALSE(world->pursuit_group()->monte_carlo);
    CHECK(world->pursuit_group()->slots.size() == 3);
    world->override_strength_level(strength_levels[0]);
    world->plan_pursuits();
    CHECK_FALSE(world->pursuit_group());
    CHECK_FALSE(world->get_enemies()[0].pursuit_goal);
    world->override_strength_level(std::nullopt);
    world->plan_pursuits();
    CHECK(world->pursuit_group());
}

TEST_CASE("the expected pursuit names who moves in which round, from where each stands to its goal") {
    for (const int strength : {1, 2, 3, 4}) {
        CAPTURE(strength);
        auto world = loop_world(strength);
        CHECK_FALSE(world->expected_pursuit());
        pursuer(*world, 0, top, left + 1);
        pursuer(*world, 1, top, left + 5);
        pursuer(*world, 2, top, left + 9);
        world->plan_pursuits();
        const auto expected = world->expected_pursuit();
        const auto &group = world->pursuit_group();
        REQUIRE(group);
        REQUIRE(expected);
        CHECK(expected->goal_round == rounds_to_goal(group->depth));
        REQUIRE(expected->pursuers.size() == group->slots.size());
        CHECK(expected->player.front() == PursuitStep{cell_center(top + 2, left + 5), 0});
        CHECK(expected->player.size() > 1);
        const auto in_order = [](const std::vector<PursuitStep> &steps) {
            for (std::size_t i = 1; i < steps.size(); ++i) {
                const auto from = Grid::cell_of(steps[i - 1].at), to = Grid::cell_of(steps[i].at);
                if (steps[i].round <= steps[i - 1].round || std::abs(from.row - to.row) > 1 ||
                    std::abs(from.column - to.column) > 1)
                    return false;
            }
            return true;
        };
        CHECK(in_order(expected->player));
        for (const auto &track : expected->pursuers) {
            CAPTURE(track.slot);
            const auto &enemy = world->get_enemies()[track.slot];
            CHECK(track.generation == enemy.generation());
            CHECK(track.steps.front() == PursuitStep{enemy.body.position, 0});
            CHECK(in_order(track.steps));
            auto goal = track.steps.front().at;
            for (const auto &step : track.steps)
                if (step.round <= expected->goal_round)
                    goal = step.at;
            REQUIRE(enemy.pursuit_goal);
            CHECK(goal == *enemy.pursuit_goal);
        }
        world->enemy_tuning().strength = 0;
        world->plan_pursuits();
        CHECK_FALSE(world->expected_pursuit());
    }
}

TEST_CASE("each mover of the expected pursuit takes the cells its speed gives it, round by round") {
    for (const int strength : {1, 2, 3, 4})
        for (const float wanted : {0.25f, 0.5f, 0.75f, 1.f, 2.f}) {
            CAPTURE(strength);
            CAPTURE(wanted);
            auto world = loop_world(strength);
            auto &first = pursuer(*world, 0, top, left + 1);
            pursuer(*world, 1, top, left + 5);
            pursuer(*world, 2, top, left + 9);
            const auto &player = world->get_player();
            const float pace = player.settling_speed(player.speed);
            const float multiplier = world->difficulty_settings().movement_multiplier;
            world->enemy_tuning().pursue_force = wanted * pace / first.settling_speed(multiplier);
            world->plan_pursuits();
            const auto expected = world->expected_pursuit();
            REQUIRE(expected);
            for (std::size_t round = 0; round < expected->player.size(); ++round)
                CHECK(expected->player[round].round == round);
            const auto quarters = std::size_t(wanted * float(kinetra::pursuit_equal_speed));
            for (const auto &track : expected->pursuers) {
                CAPTURE(track.slot);
                for (std::size_t round = 0; round < expected->player.back().round; ++round)
                    CHECK(std::size_t(std::ranges::count_if(track.steps, [&](const PursuitStep &step) {
                              return step.round <= round;
                          })) == 1 + round * quarters / kinetra::pursuit_equal_speed);
                auto goal = track.steps.front().at;
                for (const auto &step : track.steps)
                    if (step.round <= expected->goal_round)
                        goal = step.at;
                CHECK(world->get_enemies()[track.slot].pursuit_goal == goal);
            }
        }
}

TEST_CASE("a kept plan leaves each pursuer its own way when another becomes the nearest") {
    auto world = loop_world(2);
    auto &other = pursuer(*world, 0, top, left + 6);
    auto &nearest = pursuer(*world, 1, top, left + 3);
    world->plan_pursuits();
    REQUIRE(world->pursuit_group());
    REQUIRE(world->pursuit_group()->slots == std::vector<std::size_t>{1, 0});
    const auto expected = world->expected_pursuit();
    REQUIRE(other.pursuit_goal);
    REQUIRE(nearest.pursuit_goal);
    const auto goals = std::array{*other.pursuit_goal, *nearest.pursuit_goal};
    other.body.position = goals[0];
    world->plan_pursuits();
    CHECK(world->pursuit_group()->slots == std::vector<std::size_t>{0, 1});
    CHECK(world->expected_pursuit() == expected);
    CHECK(other.pursuit_goal == goals[0]);
    CHECK(nearest.pursuit_goal == goals[1]);
}

TEST_CASE("in play the expected pursuit stays in open cells and gives each of the group its own goal") {
    int planned = 0;
    for (const int strength : {1, 2, 3, 4}) {
        CAPTURE(strength);
        Application application(7, Difficulty::hard);
        application.invulnerable = true;
        auto &world = application.simulation();
        world.enemy_tuning().strength = strength;
        kinetra::Camera2D view;
        view.viewport = {1280, 720};
        view.pixels_per_unit = initial_zoom;
        for (int frame = 0; frame < 1800; ++frame) {
            CAPTURE(frame);
            Commands commands;
            const float angle = float(frame) * 0.01f;
            commands.direction = {std::cos(angle), std::sin(angle)};
            application.advance(Application::tick_seconds, commands, view);
            const auto expected = world.expected_pursuit();
            const auto &group = world.pursuit_group();
            REQUIRE(expected.has_value() == group.has_value());
            if (!expected)
                continue;
            ++planned;
            REQUIRE(expected->player.front().at == Grid::center_of(group->player_cell));
            const auto open = [&](const std::vector<PursuitStep> &steps) {
                return std::ranges::all_of(steps, [&](const PursuitStep &step) {
                    const auto cell = Grid::cell_of(step.at);
                    return world.grid().cell(cell.row, cell.column) == 0;
                });
            };
            REQUIRE(open(expected->player));
            std::vector<std::size_t> slots;
            for (const auto &track : expected->pursuers) {
                slots.push_back(track.slot);
                REQUIRE(open(track.steps));
                const auto member = std::ranges::find(group->slots, track.slot);
                REQUIRE(member != group->slots.end());
                auto goal = track.steps.front().at;
                for (const auto &step : track.steps)
                    if (step.round <= expected->goal_round)
                        goal = step.at;
                if (group->goals.empty())
                    REQUIRE(track.steps.size() == 1);
                else
                    REQUIRE(group->goals.at(std::size_t(member - group->slots.begin())) == goal);
            }
            REQUIRE(slots.size() == group->slots.size());
        }
    }
    CHECK(planned > 200);
}

TEST_CASE("a horde whose strength is set to 0 in a hunt drops its group and every goal of it (#248)") {
    for (const int strength : {1, 2, 3, 4}) {
        CAPTURE(strength);
        Application application(7, Difficulty::hard);
        application.invulnerable = true;
        auto &world = application.simulation();
        world.enemy_tuning().strength = strength;
        kinetra::Camera2D view;
        view.viewport = {1280, 720};
        view.pixels_per_unit = initial_zoom;
        int at = 0;
        const auto step = [&] {
            Commands commands;
            const float angle = float(at++) * 0.01f;
            commands.direction = {std::cos(angle), std::sin(angle)};
            application.advance(Application::tick_seconds, commands, view);
        };
        const auto goals = [&] {
            int set = 0;
            for (const auto &enemy : world.get_enemies())
                set += enemy.pursuit_goal.has_value();
            return set;
        };
        while (at < 3600 && goals() == 0)
            step();
        REQUIRE(goals() > 0);
        REQUIRE(world.expected_pursuit());
        world.enemy_tuning().strength = 0;
        for (int updates = 0; updates < 6; ++updates)
            step();
        CHECK(goals() == 0);
        CHECK_FALSE(world.pursuit_group());
        for (int updates = 0; updates < 300; ++updates) {
            step();
            REQUIRE_FALSE(world.expected_pursuit());
            REQUIRE(goals() == 0);
        }
    }
}

TEST_CASE("the search looks no farther than its goal rounds for a goal") {
    CHECK(rounds_to_goal(0) == 1);
    CHECK(rounds_to_goal(2) == 2);
    CHECK(rounds_to_goal(goal_rounds + 5) == goal_rounds);
}

TEST_CASE("two pursuers at level 2 cut the player off around a loop where level 0 queues them on one side") {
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

TEST_CASE("a pursuer with a goal comes by that goal on its way to the player (#248)") {
    for (const auto &paths : {cell_by_cell_paths, PathSettings{}}) {
        CAPTURE(int(paths.smoothing));
        auto world = walled_world();
        world->enemy_tuning().paths = paths;
        world->settings().pursuit_cycles = 1000;
        carve(world->grid(), top, left, top + 6, left + 10);
        for (int row = top; row <= top + 4; ++row)
            world->grid().set_cell(row, left + 5, 1);
        world->get_player().body.position = cell_center(top, left + 8);
        auto &enemy = pursuer(*world, 0, top, left + 2);
        enemy.line_of_sight = false;
        enemy.pursuit_goal = cell_center(top + 6, left + 1);
        const auto player = world->get_player().body.position;
        float nearest_goal = kinetra::length(enemy.body.position - *enemy.pursuit_goal);
        bool reached_player = false;
        for (int update = 0; update < 3000 && !reached_player; ++update) {
            if (update % 3 == 0)
                decide_by_state(enemy);
            enemy_update(*world);
            nearest_goal = std::min(nearest_goal, kinetra::length(enemy.body.position - *enemy.pursuit_goal));
            reached_player = kinetra::length(enemy.body.position - player) < Grid::cell_size;
        }
        CHECK_MESSAGE(reached_player, "The pursuer never reached the player");
        CHECK_MESSAGE(nearest_goal < Grid::cell_size, "The pursuer never came through its goal");
    }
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
