#include "dotio/ai/fuzzy.h"
#include "dotio/ai/wander.h"
#include "dotio/application.h"
#include "dotio/entities/neighbors.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/testing/menu_ids.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <numbers>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

using namespace dotio::testing;

namespace {
std::vector<kinetra::Vec2> population(float dt, float resources, kinetra::Vec2 active = {1120, 700},
                                      dotio::Difficulty difficulty = dotio::Difficulty::easy,
                                      float duration = 20) {
    CAPTURE(dt);
    CAPTURE(duration);
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42, difficulty);
    auto &player = world->get_player();
    const auto center = player.body.position;
    const kinetra::Vec2 retained{8000, 8000};
    world->stream_enemies(center, active / 1.75f, active * (9.f / 1.75f), retained);
    open_map(world->grid());
    player.health = player.mana = resources;
    for (int frame = 0; float(frame) < duration / dt; ++frame)
        world->stream_enemies(center, active / 1.75f, active * (9.f / 1.75f), retained, dt);
    std::vector<kinetra::Vec2> positions;
    for (const auto &enemy : world->get_enemies())
        if (enemy.is_active) {
            const auto delta = enemy.body.position - center;
            CHECK_MESSAGE((std::abs(delta.x) - enemy.body.radius > active.x / 1.75f * 1.1f ||
                           std::abs(delta.y) - enemy.body.radius > active.y / 1.75f * 1.1f),
                          "Spawned enemy body overlaps 1.1x maximum normal player view");
            for (const auto position : positions)
                CHECK_MESSAGE(kinetra::length(enemy.body.position - position) >=
                                  dotio::settings_for(difficulty).spawn_spacing,
                              "Spawn spacing allowed a dense enemy cluster");
            positions.push_back(enemy.body.position);
        }
    int local_count = 0;
    bool expanded = false;
    const auto spawn_half = world->spawn_half(active / 1.75f, active * (9.f / 1.75f));
    for (auto position : positions) {
        const auto delta = position - center;
        const bool local = std::abs(delta.x) <= active.x && std::abs(delta.y) <= active.y;
        local_count += local;
        expanded = expanded || !local;
        CHECK_MESSAGE((std::abs(delta.x) <= spawn_half.x && std::abs(delta.y) <= spawn_half.y),
                      "Spawn escaped its time-dependent placement rectangle");
    }
    CHECK_MESSAGE((!positions.empty() && local_count <= dotio::settings_for(difficulty).active_spawn_limit),
                  "Spawn admission did not bound the local population");
    if (duration >= 120)
        CHECK_MESSAGE(expanded, "Survival did not place enemies beyond the initial spawn range");
    return positions;
}

struct Encounter {
    int shots;
    float speed, acceleration, cooldown;
    bool pursuing;
};

Encounter encounter(dotio::Difficulty difficulty) {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42, difficulty);
    open_map(world->grid());
    auto &enemy = world->get_enemies()[0];
    enemy.body.position = world->get_player().body.position + kinetra::Vec2{700, 0};
    enemy.target = world->get_player().body.position;
    enemy.fear = 9;
    enemy.is_active = true;
    enemy.frozen = false;
    enter(enemy, AiState::attack);
    enemy.reset_cooldown();
    const float cooldown = enemy.weapon().cooldown();
    move_by_state(enemy);
    const float acceleration = kinetra::length(enemy.body.velocity);
    for (int tick = 0; tick < 60; ++tick)
        enemy.tick();
    int shots = 0;
    float speed = 0;
    for (const auto &arrow : world->get_arrows())
        if (arrow.is_active) {
            ++shots;
            speed = kinetra::length(arrow.body.velocity);
        }
    enter(enemy, AiState::pursue);
    count_pursuit_cycles(enemy, 10);
    return Encounter{shots, speed, acceleration, cooldown, !pursuit_exhausted(enemy)};
}

std::vector<int> cells_of(const dotio::Grid &grid) {
    std::vector<int> cells;
    for (int row = 0; row < dotio::Grid::rows; ++row)
        for (int column = 0; column < dotio::Grid::columns; ++column)
            cells.push_back(grid.cell(row, column));
    return cells;
}

dotio::Enemy &wanderer(dotio::Simulation &world, kinetra::Vec2 position, float heading, int index = 0) {
    auto &enemy = wake(world, static_cast<std::size_t>(index), position);
    enemy.wander_heading = heading;
    return enemy;
}

float wander_speed(const dotio::Simulation &world) {
    return 4 * world.enemy_tuning().wander_force * world.difficulty_settings().movement_multiplier;
}

float acceleration(dotio::Enemy &enemy, AiState state) {
    enemy.body.velocity = {};
    enemy.route.follow({cell_center(5, 60)});
    enemy.line_of_sight = true;
    enter(enemy, state);
    move_by_state(enemy);
    return kinetra::length(enemy.body.velocity);
}

float travelled(float movement_multiplier, bool pursuing) {
    auto world = fixture();
    world->settings().movement_multiplier = movement_multiplier;
    auto &enemy = world->get_enemies()[0];
    const auto start = enemy.body.position;
    enemy.wander_heading = 0;
    if (pursuing) {
        enter(enemy, AiState::pursue);
        enemy.route.follow({cell_center(5, 60)});
    }
    for (int update = 0; update < 60; ++update)
        enemy_update(*world);
    return kinetra::length(enemy.body.position - start);
}
}

TEST_CASE("incremental residency matches the terrain of a full rebuild and keeps the planner in step") {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42);
    for (int step = 0; step < 12; ++step) {
        if (step == 8)
            world->initialize(43);
        const kinetra::Vec2 center{7050.f + float(step * 100), 7950.f + float((step % 3) * 100)};
        const float half = step % 4 == 0 ? 1200.f : 2400.f;
        world->stream_enemies(center, {100, 100}, {500, 500}, {half, half});
        for (int row = 0; row < dotio::Grid::rows; ++row)
            for (int col = 0; col < dotio::Grid::columns; ++col) {
                const bool inside = row >= int(std::floor((center.y - half) / 100)) &&
                                    row <= int(std::floor((center.y + half) / 100)) &&
                                    col >= int(std::floor((center.x - half) / 100)) &&
                                    col <= int(std::floor((center.x + half) / 100));
                CHECK_MESSAGE(world->grid().cell(row, col) == (inside ? world->terrain_cell(row, col) : 1),
                              "Incremental residency changed terrain occupancy");
            }
        const auto &planner = world->grid().navigation();
        for (int row = 0; row < dotio::Grid::rows; ++row)
            for (int col = 0; col < dotio::Grid::columns; ++col)
                REQUIRE_MESSAGE(planner.blocked(row * dotio::Grid::columns + col) ==
                                    (world->grid().cell(row, col) != 0),
                                "The route planner disagrees with the raster after residency changed");
        if (step == 5) {
            world->get_player().body.position = {11250, 11250};
            world->stream_around_player();
        }
    }
}

TEST_CASE("projectile segments and line of sight stop at walls and routes and shelters avoid them") {
    auto world = fixture();
    kinetra::Vec2 hit{};
    CHECK_MESSAGE(
        ((dotio::Grid::segment_circle_intersection({{550, 300}, {550, 800}}, {550, 550}, 20, hit) & 1) &&
         std::abs(hit.y - 530) < 0.01f),
        "Vertical projectile failed continuous collision");
    CHECK_MESSAGE(
        !(dotio::Grid::segment_circle_intersection({{500, 300}, {500, 800}}, {550, 550}, 20, hit) & 1),
        "Projectile hit a circle outside its segment");
    CHECK_MESSAGE(
        (dotio::Grid::segment_circle_intersection({{550, 550}, {550, 550}}, {550, 550}, 20, hit) & 1),
        "Point segment inside circle must hit");
    world->grid().set_cell(7, 5, 1);
    CHECK_MESSAGE((world->grid().is_intersecting_any_cell({{550, 550}, {550, 900}}, hit) &&
                   std::abs(hit.y - 700) < 0.01f),
                  "Vertical line of sight must stop at wall");
    CHECK_MESSAGE(!world->grid().is_intersecting_any_cell({{450, 550}, {450, 900}}, hit),
                  "Clear vertical sight falsely blocked");
    CHECK_MESSAGE(world->grid().is_intersecting_any_cell({{550, 550}, {-50, 550}}, hit),
                  "Finite world boundary must block projectiles");
    const auto route = dotio::plan_route(world->grid(), cell_center(5, 5), cell_center(9, 5));
    REQUIRE_MESSAGE(!route.empty(), "No route around the wall");
    CHECK_MESSAGE(route.back() == cell_center(9, 5), "The route does not end at its goal");
    auto from = cell_center(5, 5);
    for (const auto waypoint : route) {
        CHECK_MESSAGE(!world->grid().is_intersecting_any_cell({from, waypoint}, hit),
                      "A route leg crosses a wall");
        from = waypoint;
    }
    CHECK(dotio::smooth_route(world->grid(), cell_center(5, 5), route, dotio::cell_by_cell_paths, 20, 50)
              .waypoints == route);
    for (const auto method : {kinetra::PathSmoothing::shortcut, kinetra::PathSmoothing::funnel,
                              kinetra::PathSmoothing::catmull_rom, kinetra::PathSmoothing::funnel_catmull_rom,
                              kinetra::PathSmoothing::chaikin, kinetra::PathSmoothing::fillet}) {
        CAPTURE(int(method));
        const auto smoothed = dotio::smooth_route(world->grid(), cell_center(5, 5), route,
                                                  {.smoothing = method, .pursuit = false}, 20, 50);
        REQUIRE_FALSE(smoothed.waypoints.empty());
        CHECK(smoothed.waypoints.back() == route.back());
        auto previous = cell_center(5, 5);
        for (const auto point : smoothed.waypoints) {
            CHECK_MESSAGE(!world->grid().is_intersecting_any_cell({previous, point}, hit),
                          "A smoothed leg crosses a wall");
            previous = point;
        }
    }
    const auto shelter = dotio::plan_shelter(world->grid(), cell_center(5, 5), {550, 950}, 2);
    REQUIRE_MESSAGE(!shelter.empty(), "No shelter behind the wall");
    CHECK_MESSAGE(world->grid().is_intersecting_any_cell({shelter.back(), {550, 950}}, hit),
                  "The shelter is in the player's sight");
    world->grid().set_cell(7, 5, 0);
}

TEST_CASE("fuzzy rules move an enemy between wander attack kamikaze recovery and pursuit") {
    CHECK_MESSAGE(dotio::Fuzzy::evaluate(400, 3, 4), "Original close/warrior/midway fuzzy rule missing");
    CHECK_MESSAGE((!dotio::Fuzzy::evaluate(2000, 3, 4) && !dotio::Fuzzy::evaluate(400, 9, 4)),
                  "Fuzzy kamikaze trigger ignored distance/fear");
    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    CHECK_MESSAGE(state_of(enemy) == AiState::wander, "Enemy must spawn wandering");
    enemy.tick();
    CHECK_MESSAGE(state_of(enemy) == AiState::attack, "Visible player must trigger attack");
    enemy.fear = 3;
    for (int i = 0; i < 3; ++i)
        enemy.weapon().fire();
    for (int health : {3, 2, 0}) {
        enemy.hits_remaining = health;
        decide_by_state(enemy);
        CHECK_MESSAGE(state_of(enemy) == AiState::attack,
                      "Fuzzy rule triggered kamikaze without exactly one health");
    }
    enemy.hits_remaining = 1;
    enemy.tick();
    CHECK_MESSAGE(state_of(enemy) == AiState::kamikaze, "Fuzzy rule must trigger kamikaze at one health");
    enemy.reset();
    enemy.fear = 9;
    enter(enemy, AiState::attack);
    for (int i = 0; i < 10; ++i)
        enemy.weapon().fire();
    enemy.tick();
    CHECK_MESSAGE(state_of(enemy) == AiState::recover, "Empty ammo must trigger recovery");
    enter(enemy, AiState::attack);
    enemy.reset();
    enemy.fear = 9;
    enter(enemy, AiState::attack);
    world->grid().set_cell(5, 7, 1);
    enemy.tick();
    CHECK_MESSAGE(state_of(enemy) == AiState::pursue, "Losing sight must trigger pursue");
    count_pursuit_cycles(enemy, 11);
    enemy.tick();
    CHECK_MESSAGE(state_of(enemy) == AiState::wander, "Expired pursuit must resume wander");
    world->grid().set_cell(5, 7, 0);
    enemy.reset();
    enter(enemy, AiState::recover);
    enemy.tick();
    CHECK_MESSAGE(state_of(enemy) == AiState::pursue, "Reloaded recovery must return to pursuit");
}

TEST_CASE("a failed escape triggers kamikaze only at exactly one health") {
    auto world = fixture();
    open_map(world->grid());
    auto &enemy = world->get_enemies()[0];
    enemy.line_of_sight = true;
    enemy.fear = 9;
    for (int i = 0; i < 10; ++i)
        enemy.weapon().fire();
    CHECK_MESSAGE(dotio::plan_shelter(world->grid(), cell_center(5, 8), enemy.target, enemy.fear).empty(),
                  "Recovery health fixture must have no shelter");
    for (int health : {3, 2, 0, 1}) {
        enemy.hits_remaining = health;
        enemy.route.stop();
        enter(enemy, AiState::recover);
        decide_by_state(enemy);
        CHECK_MESSAGE(
            (health == 1 ? state_of(enemy) == AiState::kamikaze : state_of(enemy) == AiState::recover),
            "Failed escape must only trigger kamikaze at exactly one health");
    }
}

TEST_CASE("combat rewards hits behind no wall and reset restores resources and AI state") {
    auto world = fixture();
    auto &player = world->get_player();
    auto &enemy = world->get_enemies()[0];
    player.shoot({850, 550}, false);
    CHECK_MESSAGE((player.mana == 90 && player.cooldown > 0), "Shooting must spend mana and set cooldown");
    for (auto &bolt : world->get_bolts())
        bolt.is_active = false;
    player.health = 50;
    world->add_bolt({550, 550}, {600, 0});
    world->update_bolts(1);
    CHECK_MESSAGE((!enemy.is_active && player.kills == 2 && player.health == 60), "Bolt kill/reward missing");
    enemy.reset();
    world->grid().set_cell(5, 7, 1);
    world->add_bolt({550, 550}, {600, 0});
    world->update_bolts(1);
    CHECK_MESSAGE(enemy.is_active, "Bullet killed enemy behind wall");
    world->grid().set_cell(5, 7, 0);
    world->add_arrow({550, 350}, {0, 400});
    world->update_arrows(1, false);
    CHECK_MESSAGE(player.health == 50, "Enemy arrow did not damage player");
    world->add_arrow({550, 350}, {0, 400});
    world->update_arrows(1, true);
    CHECK_MESSAGE(player.health == 50, "Debug mode must prevent projectile damage");
    world->add_bolt({550, 550}, {0, 5});
    world->reset();
    CHECK_MESSAGE((player.health == 100 && player.mana == 100 && player.kills == 1 &&
                   state_of(enemy) == AiState::wander),
                  "Reset did not restore game resources and AI state");
    for (auto &bolt : world->get_bolts())
        CHECK_MESSAGE(!bolt.is_active, "Reset retained live bolts");
    enemy.is_active = true;
    enemy.frozen = false;
    enemy.body.position = player.body.position + kinetra::Vec2{10, 0};
    enemy.target = player.body.position;
    player.mana = 50;
    enemy.tick();
    CHECK_MESSAGE(player.mana >= 70, "Contact kill must restore mana");
    CHECK_MESSAGE((!enemy.is_active && enemy.frozen && !enemy.route.following()),
                  "Contact kill bypassed the timed offscreen spawn controller");
    enemy.is_active = true;
    enemy.frozen = false;
    enemy.body.position = player.body.position + kinetra::Vec2{10, 0};
    enemy.target = player.body.position;
    enter(enemy, AiState::kamikaze);
    enemy.invulnerable = true;
    enemy.tick();
    CHECK_MESSAGE(player.health == 100, "Debug mode must protect against kamikaze contact");
}

TEST_CASE("the generated arena is reproducible per seed and its floor is connected") {
    dotio::Grid grid;
    grid.generate(42);
    const auto first = cells_of(grid);
    grid.generate(42);
    std::size_t index = 0;
    for (int row = 0; row < dotio::Grid::rows; ++row)
        for (int col = 0; col < dotio::Grid::columns; ++col) {
            CHECK_MESSAGE(grid.cell(row, col) == first[index++], "Arena seed is not reproducible");
            CHECK_MESSAGE(grid.cell(row, col) == grid.terrain_cell(42, row, col),
                          "Streamed window differs from absolute terrain");
        }
    std::vector<std::pair<int, int>> queue{{2, 2}};
    std::vector<bool> visited(std::size_t{dotio::Grid::rows} * dotio::Grid::columns);
    visited[2 * dotio::Grid::columns + 2] = true;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto [row, col] = queue[i];
        for (const auto &[dy, dx] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int y = row + dy, x = col + dx;
            if (y < 0 || x < 0 || y >= dotio::Grid::rows || x >= dotio::Grid::columns)
                continue;
            const auto id = static_cast<std::size_t>(y) * dotio::Grid::columns + static_cast<std::size_t>(x);
            if (!visited[id] && !grid.cell(y, x)) {
                visited[id] = true;
                queue.emplace_back(y, x);
            }
        }
    }
    bool changed = false;
    for (int row = 0; row < dotio::Grid::rows; ++row)
        for (int col = 0; col < dotio::Grid::columns; ++col)
            CHECK_MESSAGE((row >= 128 || col >= 128 || grid.cell(row, col) ||
                           visited[static_cast<std::size_t>(row * dotio::Grid::columns + col)]),
                          "Disconnected arena floor");
    grid.generate(43);
    changed = cells_of(grid) != first;
    CHECK_MESSAGE(changed, "Different arena seeds produced identical geometry");
}

namespace {
std::uint64_t terrain_hash(std::uint32_t seed) {
    const dotio::Grid grid;
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (int row = 0; row < 160; ++row)
        for (int column = 0; column < 160; ++column) {
            hash ^= static_cast<std::uint64_t>(grid.terrain_cell(seed, row, column));
            hash *= 0x100000001b3ull;
        }
    return hash;
}
}

TEST_CASE("a seed carves its recorded terrain") {
    CHECK(terrain_hash(42) == 0x147bf0c5182a4869ull);
    CHECK(terrain_hash(7) == 0x2b222c83e697421bull);
}

namespace {
int fingerprint_code(AiState state) {
    switch (state) {
    case AiState::wander:
        return 0;
    case AiState::attack:
        return 1;
    case AiState::pursue:
        return 2;
    case AiState::recover:
        return 4;
    case AiState::kamikaze:
        return 8;
    case AiState::hunt:
        return 16;
    }
    throw std::invalid_argument("Unknown Dotio AI state");
}

struct Coverage {
    std::size_t waypoints{}, passing_targets{}, passing_events{}, arrows{}, bolts{}, props{};
    std::uint64_t resets{};
};

std::uint64_t scripted_run(std::uint32_t seed, int seconds, Coverage *coverage = nullptr,
                           dotio::Difficulty difficulty = dotio::Difficulty::medium,
                           const std::function<void(dotio::Application &)> &prepare = {}) {
    auto application = std::make_unique<dotio::Application>(seed, difficulty);
    if (coverage) {
        application->simulation().set_passing(true);
        application->simulation().enemy_tuning().wander = dotio::WanderMode::path;
    }
    if (prepare)
        prepare(*application);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&hash](double value) {
        hash = (hash ^ std::uint64_t(std::int64_t(std::llround(value * 64)))) * 1099511628211ull;
    };
    for (int tick = 0; tick < seconds * 60; ++tick) {
        const float angle = float(tick) * 0.01f;
        dotio::Commands commands;
        commands.direction = {std::cos(angle), std::sin(angle)};
        commands.shoot = tick % 30 < 15;
        commands.aim = camera.position + kinetra::Vec2{std::cos(angle * 3), std::sin(angle * 3)} * 10.f;
        application->advance(1.0 / 60, commands, camera);
        auto &world = application->simulation();
        const auto &player = world.get_player();
        mix(player.body.position.x);
        mix(player.body.position.y);
        mix(player.health);
        mix(player.kills);
        mix(double(world.reset_count()));
        for (auto &enemy : world.get_enemies()) {
            if (!enemy.is_active)
                continue;
            mix(enemy.body.position.x);
            mix(enemy.body.position.y);
            mix(enemy.fear);
            mix(fingerprint_code(state_of(enemy)));
            if (!coverage)
                continue;
            mix(double(enemy.route.route().size()));
            for (const auto waypoint : enemy.route.route()) {
                mix(waypoint.x);
                mix(waypoint.y);
                ++coverage->waypoints;
            }
            mix(enemy.passing_target.has_value());
            if (enemy.passing_target) {
                mix(enemy.passing_target->x);
                mix(enemy.passing_target->y);
                ++coverage->passing_targets;
            }
        }
        if (!coverage)
            continue;
        for (const auto &event : world.passing_events()) {
            mix(double(event.kind));
            mix(double(event.plan));
            mix(double(event.movers[0]));
            mix(double(event.movers[1]));
            mix(event.outcome ? double(*event.outcome) : -1.0);
            ++coverage->passing_events;
        }
        for (const auto &arrow : world.get_arrows())
            if (arrow.is_active) {
                mix(arrow.body.position.x);
                mix(arrow.body.position.y);
                ++coverage->arrows;
            }
        for (const auto &bolt : world.get_bolts())
            if (bolt.is_active) {
                mix(bolt.body.position.x);
                mix(bolt.body.position.y);
                ++coverage->bolts;
            }
        for (const auto &prop : world.get_objects()) {
            mix(prop.body.position.x);
            mix(prop.body.position.y);
            ++coverage->props;
        }
    }
    if (coverage)
        coverage->resets = application->simulation().reset_count();
    return hash;
}
}

namespace {
void take_cell_by_cell_routes(dotio::Application &application) {
    application.simulation().enemy_tuning().paths = dotio::cell_by_cell_paths;
}
}

TEST_CASE("one seed and one command sequence give the same run and another seed differs" *
          doctest::test_suite("long")) {
    const auto first = scripted_run(42, 30);
    CHECK_MESSAGE(first == scripted_run(42, 30), "The same seed and commands gave two different runs");
    CHECK_MESSAGE(first != scripted_run(43, 30), "Two seeds gave the same run");
}

TEST_CASE("every new game plays bit for bit as one with the smoothed routes switched on (#247)" *
          doctest::test_suite("long")) {
    constexpr dotio::PathSettings switched_on{.smoothing = kinetra::PathSmoothing::fillet, .pursuit = true};
    const auto ticks = [](dotio::Difficulty difficulty, std::optional<dotio::PathSettings> paths) {
        auto application = std::make_unique<dotio::Application>(42, difficulty);
        CHECK(application->simulation().enemy_tuning().strength == 0);
        if (paths)
            application->simulation().enemy_tuning().paths = *paths;
        kinetra::Camera2D camera;
        camera.viewport = {1280, 720};
        camera.pixels_per_unit = dotio::initial_zoom;
        std::vector<std::uint64_t> fingerprints;
        for (int tick = 0; tick < 30 * 60; ++tick) {
            const float angle = float(tick) * 0.01f;
            dotio::Commands commands;
            commands.direction = {std::cos(angle), std::sin(angle)};
            application->advance(1.0 / 60, commands, camera);
            fingerprints.push_back(application->fingerprint());
        }
        return fingerprints;
    };
    for (std::size_t index = 0; index < dotio::difficulty_count; ++index) {
        const auto difficulty = static_cast<dotio::Difficulty>(index);
        CAPTURE(dotio::difficulty_word(difficulty));
        CHECK(dotio::Balance(difficulty).tuning.paths == switched_on);
        CHECK(ticks(difficulty, std::nullopt) == ticks(difficulty, switched_on));
        const auto on = [&switched_on](dotio::Application &application) {
            application.simulation().enemy_tuning().paths = switched_on;
        };
        CHECK(scripted_run(42, 60, nullptr, difficulty) == scripted_run(42, 60, nullptr, difficulty, on));
        CHECK(scripted_run(42, 60, nullptr, difficulty) !=
              scripted_run(42, 60, nullptr, difficulty, take_cell_by_cell_routes));
    }
}

TEST_CASE("a world restarted on a seed runs as a new world of that seed and difficulty (#477)" *
          doctest::test_suite("long")) {
    const auto restarted = [](std::uint32_t seed, dotio::Difficulty difficulty) {
        return [seed, difficulty](dotio::Application &application) {
            auto &world = application.simulation();
            world.set_after_death(dotio::AfterDeath::wait);
            kinetra::Camera2D camera;
            camera.viewport = {1280, 720};
            camera.pixels_per_unit = dotio::initial_zoom;
            dotio::Commands commands;
            commands.direction = {1, 0};
            commands.shoot = true;
            for (int tick = 0; tick < 600; ++tick)
                application.advance(1.0 / 60, commands, camera);
            world.end_round(dotio::DeathCause::arrow, {-1, 0});
            REQUIRE(world.round_over());
            application.restart(seed, dotio::Balance(difficulty));
            CHECK(&application.simulation() == &world);
            CHECK(application.simulation().reset_count() == 0);
            CHECK_FALSE(application.simulation().round_over());
            CHECK(application.simulation().after_death() == dotio::AfterDeath::wait);
            world.set_after_death(dotio::AfterDeath::restart);
        };
    };
    CHECK(scripted_run(42, 20) ==
          scripted_run(7, 20, nullptr, dotio::Difficulty::medium, restarted(42, dotio::Difficulty::medium)));
    CHECK(scripted_run(42, 20, nullptr, dotio::Difficulty::hard) ==
          scripted_run(7, 20, nullptr, dotio::Difficulty::easy, restarted(42, dotio::Difficulty::hard)));
}

TEST_CASE(
    "a world restarted on a tuned balance runs with that balance, not the old world's or its preset (#477)" *
    doctest::test_suite("long")) {
    dotio::Balance tuned(dotio::Difficulty::hard);
    tuned.settings.active_spawn_limit = 3;
    tuned.settings.projectile_speed = 21;
    tuned.tuning.wander = dotio::WanderMode::path;
    const auto as_tuned = [&tuned](dotio::Application &application) {
        application.simulation().settings() = tuned.settings;
        application.simulation().enemy_tuning() = tuned.tuning;
    };
    const auto restarted = [&tuned](dotio::Application &application) {
        application.simulation().settings().active_spawn_limit = 30;
        application.simulation().enemy_tuning().wander = dotio::WanderMode::steering;
        kinetra::Camera2D camera;
        camera.viewport = {1280, 720};
        camera.pixels_per_unit = dotio::initial_zoom;
        for (int frame = 0; frame < 120; ++frame)
            application.advance(1.0 / 60, {}, camera);
        application.restart(42, tuned);
        CHECK(application.simulation().settings() == tuned.settings);
        CHECK(application.simulation().enemy_tuning() == tuned.tuning);
    };
    CHECK(scripted_run(42, 15, nullptr, dotio::Difficulty::hard, as_tuned) ==
          scripted_run(7, 15, nullptr, dotio::Difficulty::easy, restarted));
}

TEST_CASE(
    "a restart keeps the viewer's settings and drops the old world's selection and explored map (#477)") {
    auto application = std::make_unique<dotio::Application>(42, dotio::Difficulty::medium);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    for (int frame = 0; frame < 30; ++frame)
        application->advance(1.0 / 60, {}, camera);
    REQUIRE(application->explored().bounds());
    auto &enemy = application->simulation().get_enemies()[0];
    enemy.reset();
    enemy.body.position = application->simulation().get_player().body.position + kinetra::Vec2{100, 0};
    application->select_enemy(dotio::to_world(enemy.body.position));
    REQUIRE(application->selected_enemy() == &enemy);
    application->debug = application->invulnerable = application->ghost = true;
    application->statistics = application->frame_times = application->camera_locked = true;
    application->ups = 30;
    application->time().slower();
    application->time().set_paused(true);
    application->layers.toggle(dotio::Layer::trail);
    const auto layers = application->layers;
    REQUIRE(layers != dotio::starting_layers);
    const double speed = application->time().speed();
    REQUIRE(speed != 1.0);
    application->game_tick().disable(dotio::decide_system);

    application->restart(42, dotio::Balance(dotio::Difficulty::medium));
    for (std::size_t system = 0; system < dotio::GameTick::size; ++system)
        CHECK(application->game_tick().enabled(system) == (system != dotio::decide_system));
    CHECK(application->debug);
    CHECK(application->invulnerable);
    CHECK(application->ghost);
    CHECK(application->statistics);
    CHECK(application->frame_times);
    CHECK(application->camera_locked);
    CHECK(application->ups == 30);
    CHECK(application->time().paused());
    CHECK(application->time().speed() == speed);
    CHECK(application->layers == layers);
    CHECK(application->selected_enemy() == nullptr);
    CHECK_FALSE(application->inspect_enemy());
    CHECK_FALSE(application->explored().bounds());
    application->simulation().get_enemies()[0].reset();
    CHECK(application->selected_enemy() == nullptr);
}

namespace {
kinetra::Vec2 free_cell(dotio::Simulation &world, std::mt19937 &random) {
    for (;;) {
        const int row = 3 + int(random() % 124), column = 3 + int(random() % 124);
        if (!world.grid().cell(row, column))
            return cell_center(row, column);
    }
}

bool clear_of_walls(const dotio::Grid &grid, kinetra::Vec2 from, std::span<const kinetra::Vec2> route) {
    for (const auto waypoint : route) {
        kinetra::Vec2 hit{};
        if (grid.is_intersecting_any_cell({from, waypoint}, hit))
            return false;
        from = waypoint;
    }
    return true;
}
}

TEST_CASE("routes between free cells of generated mazes exist and stay clear of walls") {
    for (const std::uint32_t seed : {1u, 7u, 42u}) {
        CAPTURE(seed);
        auto world = std::make_unique<dotio::Simulation>();
        world->initialize(seed);
        std::mt19937 random(seed);
        for (int pair = 0; pair < 40; ++pair) {
            const auto from = free_cell(*world, random), to = free_cell(*world, random);
            const auto route = dotio::plan_route(world->grid(), from, to);
            REQUIRE_MESSAGE(!route.empty(), "No route between two cells of the connected floor");
            CHECK_MESSAGE(route.back() == to, "A route ends away from its goal");
            CHECK_MESSAGE(clear_of_walls(world->grid(), from, route), "A route leg crosses a wall");
        }
    }
}

namespace {
float sharpest_turn(kinetra::Vec2 from, std::span<const kinetra::Vec2> route) {
    float sharpest = 0;
    for (std::size_t i = 0; i + 1 < route.size(); ++i) {
        const auto in = route[i] - from, out = route[i + 1] - route[i];
        if (kinetra::length(in) > 0 && kinetra::length(out) > 0)
            sharpest = std::max(sharpest, std::abs(kinetra::signed_angle(in, out)));
        from = route[i];
    }
    return sharpest;
}
}

TEST_CASE("a new world rounds its routes, which keep their goal and the enemy's clearance (#247)") {
    int turned = 0, rounded = 0;
    for (const std::uint32_t seed : {1u, 7u, 42u}) {
        CAPTURE(seed);
        auto world = std::make_unique<dotio::Simulation>();
        world->initialize(seed);
        std::mt19937 random(seed);
        for (int pair = 0; pair < 40; ++pair) {
            const auto from = free_cell(*world, random), to = free_cell(*world, random);
            auto &enemy = wake(*world, 0, from);
            const auto planned = dotio::plan_route(world->grid(), from, to);
            const auto route = enemy.smoothed(planned);
            REQUIRE_FALSE(route.empty());
            CHECK_MESSAGE(route.back() == to, "A rounded route ends away from its goal");
            const kinetra::Vec2 footprint{enemy.body.radius, enemy.body.radius};
            auto previous = from;
            for (const auto waypoint : route) {
                CHECK_MESSAGE(world->grid().navigation().clear(previous, waypoint, footprint),
                              "An enemy on a rounded leg touches a wall");
                previous = waypoint;
            }
            turned += sharpest_turn(from, planned) > 1.5f;
            rounded += sharpest_turn(from, planned) > 1.5f && sharpest_turn(from, route) < 1.5f;
        }
    }
    CAPTURE(turned);
    CHECK(turned > 60);
    CHECK_MESSAGE(rounded > turned / 2, "Most routes with a square corner kept one");
}

TEST_CASE("the rounded route of an elite and of a hunter leaves room for its own size (#247, #479)") {
    int tighter = 0;
    for (const AiState state : {AiState::pursue, AiState::hunt})
        for (const std::uint32_t seed : {1u, 7u, 42u}) {
            CAPTURE(int(state));
            CAPTURE(seed);
            auto world = std::make_unique<dotio::Simulation>();
            world->initialize(seed);
            const auto &navigation = world->grid().navigation();
            std::mt19937 random(seed);
            for (int pair = 0; pair < 40; ++pair) {
                const auto from = free_cell(*world, random), to = free_cell(*world, random);
                auto &enemy = wake(*world, 0, from);
                const auto planned = dotio::plan_route(world->grid(), from, to);
                enemy.set_elite(false);
                const auto ordinary = enemy.smoothed(planned);
                if (state == AiState::hunt)
                    enter(enemy, state);
                else
                    enemy.set_elite(true);
                REQUIRE(enemy.body.radius > dotio::Enemy::radius);
                const auto touches = [&](std::span<const kinetra::Vec2> route) {
                    auto previous = from;
                    for (const auto waypoint : route) {
                        if (!navigation.clear(previous, waypoint, {enemy.body.radius, enemy.body.radius}))
                            return true;
                        previous = waypoint;
                    }
                    return false;
                };
                const auto route = enemy.smoothed(planned);
                REQUIRE_FALSE(route.empty());
                CHECK(route.back() == to);
                CHECK_FALSE_MESSAGE(touches(route), "A large enemy on a rounded leg touches a wall");
                tighter += touches(ordinary);
                enter(enemy, AiState::pursue);
            }
        }
    CHECK_MESSAGE(tighter > 0, "No route told a large enemy from an ordinary one");
}

TEST_CASE("an enemy plans a route at every force and speed that validation accepts (#247)") {
    for (const float force : {0.f, std::numeric_limits<float>::min(), 1e-6f, 0.05f, dotio::max_state_force})
        for (const float multiplier : {0.f, 0.25f, 1.f, dotio::max_movement_multiplier}) {
            CAPTURE(force);
            CAPTURE(multiplier);
            auto world = std::make_unique<dotio::Simulation>();
            world->initialize(42);
            world->enemy_tuning().pursue_force = force;
            world->settings().movement_multiplier = multiplier;
            REQUIRE_NOTHROW(dotio::validate(world->enemy_tuning()));
            REQUIRE_NOTHROW(dotio::validate(world->settings()));
            std::mt19937 random(42);
            for (int pair = 0; pair < 10; ++pair) {
                const auto from = free_cell(*world, random), to = free_cell(*world, random);
                auto &enemy = wake(*world, 0, from);
                std::vector<kinetra::Vec2> route;
                REQUIRE_NOTHROW(route = enemy.smoothed(dotio::plan_route(world->grid(), from, to)));
                REQUIRE_FALSE(route.empty());
                CHECK(route.back() == to);
                CHECK(clear_of_walls(world->grid(), from, route));
            }
        }
}

TEST_CASE("a pursuer far away in a generated maze reaches a hidden player along one route") {
    for (const std::uint32_t seed : {1u, 7u, 42u}) {
        CAPTURE(seed);
        auto world = std::make_unique<dotio::Simulation>();
        world->initialize(seed);
        world->settings().pursuit_cycles = 1000;
        auto &player = world->get_player();
        std::mt19937 random(seed);
        kinetra::Vec2 start{};
        std::size_t length = 0;
        for (int attempt = 0; attempt < 400 && length <= 50; ++attempt) {
            start = free_cell(*world, random);
            kinetra::Vec2 hit{};
            if (world->grid().is_intersecting_any_cell({start, player.body.position}, hit))
                length = dotio::plan_route(world->grid(), start, player.body.position).size();
        }
        REQUIRE_MESSAGE(length > 50, "The maze has no hidden cell more than 50 cells from the player");
        CAPTURE(length);
        auto &enemy = wake(*world, 0, start);
        enter(enemy, AiState::pursue);
        int updates = 0, plans = 0;
        std::size_t remaining = 0;
        for (; updates < 120 * 60 && state_of(enemy) == AiState::pursue; ++updates) {
            run(*world, 1, updates);
            plans += enemy.route.route().size() > remaining;
            remaining = enemy.route.route().size();
        }
        CAPTURE(updates);
        CHECK_MESSAGE(state_of(enemy) == AiState::attack, "The pursuer did not get the player in sight");
        CHECK_MESSAGE(plans <= 2, "A pursuit of a standing player replanned its route");
    }
}

namespace {
struct Stillness {
    int moving{}, longest{};
};

bool moves(dotio::Enemy &enemy) {
    return state_of(enemy) != AiState::attack &&
           (state_of(enemy) != AiState::recover || enemy.route.following());
}

bool pursues(dotio::Enemy &enemy) {
    return state_of(enemy) == AiState::pursue;
}

Stillness around_standing_player(std::uint32_t seed, dotio::Difficulty difficulty,
                                 const dotio::PathSettings &paths, bool (*counts)(dotio::Enemy &)) {
    auto application = std::make_unique<dotio::Application>(seed, difficulty);
    application->simulation().enemy_tuning().paths = paths;
    application->debug = application->invulnerable = true;
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    auto &enemies = application->simulation().get_enemies();
    struct Anchor {
        kinetra::Vec2 position;
        int since{};
    };
    std::vector<Anchor> anchors(enemies.get_capacity());
    Stillness result;
    for (int tick = 0; tick < 90 * 60; ++tick) {
        application->advance(1.0 / 60, {}, camera);
        std::size_t index = 0;
        for (auto &enemy : enemies) {
            auto &anchor = anchors[index++];
            if (!enemy.is_active || enemy.frozen || !counts(enemy) ||
                kinetra::length(enemy.body.position - anchor.position) > 25) {
                anchor = {enemy.body.position, tick};
                continue;
            }
            ++result.moving;
            result.longest = std::max(result.longest, tick - anchor.since);
        }
    }
    return result;
}
}

TEST_CASE("no enemy stands still in a moving state around a standing player for two seconds" *
          doctest::test_suite("long")) {
    for (const auto &[difficulty, paths] : {std::pair{dotio::Difficulty::easy, dotio::PathSettings{}},
                                            std::pair{dotio::Difficulty::easy, dotio::cell_by_cell_paths},
                                            std::pair{dotio::Difficulty::hard, dotio::cell_by_cell_paths}}) {
        const auto result = around_standing_player(5, difficulty, paths, moves);
        CHECK_MESSAGE(result.moving > 0, "No enemy was simulated");
        CHECK_MESSAGE(result.longest < 120, "An enemy in a moving state stood still for two seconds");
    }
}

TEST_CASE("a pursuer keeps the smoothed waypoint behind it that leads around a wall (#1561)") {
    auto world = fixture();
    auto &grid = world->grid();
    open_map(grid);
    for (int column = 10; column < 15; ++column)
        grid.set_cell(10, column, 1);
    world->get_player().body.position = cell_center(15, 10);
    const kinetra::Vec2 beside{1013, 980.5f};
    auto &enemy = wake(*world, 0, beside);
    enemy.target = cell_center(15, 10);
    enter(enemy, AiState::pursue);
    run(*world, 3);
    REQUIRE(enemy.route.route().size() > 1);
    CHECK_MESSAGE(enemy.route.route().front().x < beside.x, "The way around the wall is lost");
    int updates = 3;
    for (; updates < 120 && state_of(enemy) == AiState::pursue; ++updates)
        run(*world, 1, updates);
    CAPTURE(updates);
    CHECK_MESSAGE(state_of(enemy) == AiState::attack, "The pursuer pushes against the wall");
}

TEST_CASE("no pursuer pushes against a wall around a standing player for two seconds (#1561)" *
          doctest::test_suite("long")) {
    for (const auto &[seed, difficulty] :
         {std::pair{1u, dotio::Difficulty::easy}, std::pair{5u, dotio::Difficulty::hard},
          std::pair{10148u, dotio::Difficulty::hard}, std::pair{10580u, dotio::Difficulty::hard},
          std::pair{10772u, dotio::Difficulty::hard}}) {
        CAPTURE(seed);
        const auto result = around_standing_player(seed, difficulty, {}, pursues);
        CHECK_MESSAGE(result.moving > 0, "No enemy pursued");
        CHECK_MESSAGE(result.longest < 120, "A pursuer stood still for two seconds");
    }
}

TEST_CASE("an enemy beside a wall gets around it to the player from every side (#1561)") {
    const kinetra::Vec2 middle = cell_center(12, 12);
    for (const AiState state : {AiState::pursue, AiState::kamikaze, AiState::hunt})
        for (int turn = 0; turn < 4; ++turn)
            for (const bool mirrored : {false, true}) {
                CAPTURE(int(state));
                CAPTURE(turn);
                CAPTURE(mirrored);
                const auto placed = [&](kinetra::Vec2 point) {
                    kinetra::Vec2 offset = point - middle;
                    if (mirrored)
                        offset.x = -offset.x;
                    for (int quarter = 0; quarter < turn; ++quarter)
                        offset = {-offset.y, offset.x};
                    return middle + offset;
                };
                auto world = fixture();
                auto &grid = world->grid();
                for (int column = 10; column < 15; ++column) {
                    const auto cell = dotio::Grid::cell_of(placed(cell_center(10, column)));
                    grid.set_cell(cell.row, cell.column, 1);
                }
                const kinetra::Vec2 goal = placed(cell_center(15, 10));
                world->get_player().body.position = goal;
                auto &enemy = wake(*world, 0, placed({1013, 980.5f}));
                enemy.target = goal;
                enter(enemy, state);
                int updates = 0;
                while (updates < 120 && !(updates > 3 && enemy.line_of_sight))
                    run(*world, 1, updates++);
                CHECK_MESSAGE(enemy.line_of_sight, "The enemy pushes against the wall");
            }
}

namespace {
struct RouteTraffic {
    int dropped{}, blocked{}, trips{}, arrived{}, in_sight{};
};

RouteTraffic enemies_on_routes(std::uint32_t seed, AiState state, int enemies, int trips,
                               float radius = dotio::Enemy::radius) {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(seed, dotio::Difficulty::hard);
    world->enemy_tuning().wander = dotio::WanderMode::path;
    const auto &grid = world->grid();
    const auto &navigation = grid.navigation();
    std::mt19937 random(seed);
    RouteTraffic traffic;
    for (int trip = 0; trip < trips; ++trip) {
        for (auto &enemy : world->get_enemies())
            enemy.is_active = false;
        for (int slot = 0; slot < enemies; ++slot) {
            std::vector<kinetra::Vec2> route;
            kinetra::Vec2 start{};
            const kinetra::Vec2 middle =
                slot == 0 ? free_cell(*world, random) : world->get_enemies()[0].body.position;
            while (route.size() < 4 || route.size() > 25) {
                const auto near = [&] {
                    const float x = kinetra::uniform_between(random, -600, 600);
                    const float y = kinetra::uniform_between(random, -600, 600);
                    return middle + kinetra::Vec2{x, y};
                };
                start = near();
                const auto goal = near();
                const auto from = dotio::Grid::cell_of(start);
                route.clear();
                if (from.row >= 0 && grid.cell(from.row, from.column) == 0 &&
                    navigation.clear(goal, goal, {radius, radius}))
                    route = dotio::plan_route(grid, start, goal);
            }
            auto &enemy = wake(*world, std::size_t(slot), start);
            enemy.body.radius = radius;
            grid.handle_grid_collision(enemy);
            enter(enemy, state);
            enemy.line_of_sight = false;
            enemy.route.follow(enemy.smoothed(std::move(route)));
        }
        std::vector<std::vector<kinetra::Vec2>> before(static_cast<std::size_t>(enemies));
        std::vector<kinetra::Vec2> positions(before.size());
        for (int update = 0; update < 20 * 60; ++update) {
            world->pass_enemies();
            for (std::size_t slot = 0; slot < before.size(); ++slot) {
                const auto &enemy = world->get_enemies()[slot];
                before[slot].assign(enemy.route.route().begin(), enemy.route.route().end());
                positions[slot] = enemy.body.position;
            }
            world->update_enemies(1, false);
            for (std::size_t slot = 0; slot < before.size(); ++slot) {
                const auto &enemy = world->get_enemies()[slot];
                const auto after = enemy.route.route();
                if (after.empty() || after.size() == before[slot].size())
                    continue;
                ++traffic.dropped;
                traffic.blocked += !navigation.clear(positions[slot], after.front(), {radius, radius});
            }
        }
        for (int slot = 0; slot < enemies; ++slot) {
            const auto &enemy = world->get_enemies()[std::size_t(slot)];
            ++traffic.trips;
            traffic.arrived += !enemy.route.following();
            kinetra::Vec2 wall{};
            traffic.in_sight +=
                enemy.route.following() &&
                !grid.is_intersecting_any_cell({enemy.body.position, *enemy.route.goal()}, wall);
        }
    }
    return traffic;
}
}

TEST_CASE("an enemy loses a waypoint only when the way on is clear, in every state with a route (#1561)" *
          doctest::test_suite("long")) {
    for (const AiState state : {AiState::wander, AiState::pursue, AiState::recover, AiState::kamikaze}) {
        CAPTURE(int(state));
        for (const std::uint32_t seed : {1u, 2u, 3u}) {
            CAPTURE(seed);
            const auto traffic = enemies_on_routes(seed, state, 6, 6);
            CHECK(traffic.dropped > 20);
            CHECK_MESSAGE(traffic.blocked == 0, "A waypoint went while a wall is in the way");
        }
    }
}

TEST_CASE("a hunter and an elite, larger than the others, keep the waypoints they need too and come to "
          "their goal or in sight of it (#479)" *
          doctest::test_suite("long")) {
    for (const auto &[state, radius] : {std::pair{AiState::hunt, dotio::Enemy::hunter_radius},
                                        std::pair{AiState::pursue, dotio::Enemy::elite_radius}}) {
        CAPTURE(int(state));
        const auto crowd = enemies_on_routes(1, state, 6, 6, radius);
        CHECK(crowd.dropped > 20);
        CHECK_MESSAGE(crowd.blocked == 0, "A waypoint went while a wall is in the way");
        const auto alone = enemies_on_routes(138, state, 1, 200, radius);
        CHECK(alone.trips == 200);
        CHECK(alone.arrived + alone.in_sight == alone.trips);
        CHECK(alone.in_sight <= 2);
    }
}

TEST_CASE("an enemy alone on a smoothed route in the maze arrives, in every state with a route (#1561)" *
          doctest::test_suite("long")) {
    for (const AiState state : {AiState::pursue, AiState::recover, AiState::kamikaze}) {
        CAPTURE(int(state));
        const auto traffic = enemies_on_routes(138, state, 1, 200);
        CHECK(traffic.trips == 200);
        CHECK(traffic.arrived == traffic.trips);
    }
}

TEST_CASE("a shelter search that found nothing is repeated only after a cell or a wall changes") {
    auto world = fixture();
    auto &grid = world->grid();
    open_map(grid);
    for (int column = 7; column <= 13; ++column)
        grid.set_cell(4, column, 1);
    auto &enemy = world->get_enemies()[0];
    enemy.body.position = cell_center(12, 10);
    enemy.target = cell_center(10, 10);
    enemy.line_of_sight = true;
    enemy.fear = 2;
    for (int i = 0; i < 10; ++i)
        enemy.weapon().fire();
    enemy.hits_remaining = 2;
    enemy.route.stop();
    enter(enemy, AiState::recover);
    REQUIRE_MESSAGE(dotio::plan_shelter(grid, enemy.body.position, enemy.target, enemy.fear).empty(),
                    "The fixture must have no shelter on the enemy's side");
    decide_by_state(enemy);
    CHECK_MESSAGE((state_of(enemy) == AiState::recover && !enemy.route.following()),
                  "No shelter: the enemy keeps recovering");

    enemy.hits_remaining = 1;
    decide_by_state(enemy);
    CHECK_MESSAGE(state_of(enemy) == AiState::kamikaze,
                  "A remembered failed search must still turn kamikaze at one hit");
    enemy.hits_remaining = 2;
    enter(enemy, AiState::recover);

    enemy.target = cell_center(14, 10);
    decide_by_state(enemy);
    REQUIRE_MESSAGE(enemy.route.following(), "A new player cell must search again and find the shelter");
    kinetra::Vec2 hit{};
    CHECK_MESSAGE(enemy.route.goal()->y < 4 * dotio::Grid::cell_size, "The shelter lies behind the wall");
    CHECK(grid.is_intersecting_any_cell({*enemy.route.goal(), enemy.target}, hit));

    enemy.target = cell_center(10, 10);
    decide_by_state(enemy);
    REQUIRE(enemy.route.goal()->y < 4 * dotio::Grid::cell_size);
    for (int column = 7; column <= 13; ++column)
        grid.set_cell(18, column, 1);
    decide_by_state(enemy);
    REQUIRE(enemy.route.following());
    CHECK_MESSAGE(enemy.route.goal()->y > 18 * dotio::Grid::cell_size,
                  "Changed walls must search again and find the new shelter");
}

TEST_CASE("a failed shelter search outlives a visit to another state and a pursuit starts anew") {
    auto world = fixture();
    auto &grid = world->grid();
    open_map(grid);
    for (int column = 7; column <= 13; ++column)
        grid.set_cell(4, column, 1);
    auto &enemy = world->get_enemies()[0];
    enemy.body.position = cell_center(12, 10);
    enemy.target = cell_center(10, 10);
    enemy.line_of_sight = true;
    enemy.fear = 2;
    for (int i = 0; i < 10; ++i)
        enemy.weapon().fire();
    enemy.hits_remaining = 2;
    enemy.route.stop();
    CHECK_FALSE(failed_shelter(enemy));
    enter(enemy, AiState::recover);
    decide_by_state(enemy);
    REQUIRE(state_of(enemy) == AiState::recover);
    const auto failed = failed_shelter(enemy);
    REQUIRE_MESSAGE(failed, "The fixture's search must find nothing");

    enter(enemy, AiState::pursue);
    CHECK(pursuit_cycles(enemy) == 0);
    count_pursuit_cycles(enemy, 3);
    CHECK(pursuit_cycles(enemy) == 3);
    CHECK(failed_shelter(enemy) == failed);
    enter(enemy, AiState::recover);
    CHECK(failed_shelter(enemy) == failed);
    enemy.hits_remaining = 1;
    decide_by_state(enemy);
    CHECK(state_of(enemy) == AiState::kamikaze);
    CHECK(failed_shelter(enemy) == failed);

    enter(enemy, AiState::pursue);
    CHECK(pursuit_cycles(enemy) == 0);
    count_pursuit_cycles(enemy, 3);
    enter(enemy, AiState::attack);
    grid.set_cell(11, 10, 1);
    enemy.line_of_sight = false;
    enemy.weapon().refill();
    enemy.hits_remaining = 2;
    decide_by_state(enemy);
    REQUIRE(state_of(enemy) == AiState::pursue);
    CHECK(pursuit_cycles(enemy) == 0);
    const auto generation = enemy.generation();
    enemy.reset();
    CHECK(state_of(enemy) == AiState::wander);
    REQUIRE(failed_shelter(enemy));
    CHECK(failed_shelter(enemy)->generation == generation);
    CHECK(enemy.generation() != generation);
}

TEST_CASE("a pursuer without sight counts a cycle per cooldown and gives up after the difficulty's cycles") {
    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    enemy.line_of_sight = false;
    enter(enemy, AiState::pursue);
    enemy.reset_cooldown();
    const int cycles = world->difficulty_settings().pursuit_cycles;
    REQUIRE(cycles > 1);
    for (int cycle = 0; cycle < cycles; ++cycle) {
        CAPTURE(cycle);
        decide_by_state(enemy);
        REQUIRE(state_of(enemy) == AiState::pursue);
        CHECK(pursuit_cycles(enemy) == cycle);
        enemy.weapon().count_down(enemy.weapon().cooldown());
        decide_by_state(enemy);
        REQUIRE(state_of(enemy) == AiState::pursue);
        CHECK(pursuit_cycles(enemy) == cycle + 1);
    }
    decide_by_state(enemy);
    CHECK(state_of(enemy) == AiState::wander);
}

TEST_CASE("an enemy passes each waypoint within its reach and its trip ends with the last one") {
    const dotio::PassWithin pass{10};
    std::vector<kinetra::Vec2> waypoints{{100, 0}, {200, 0}};
    CHECK(pass({80, 0}, waypoints) == kinetra::Vec2{100, 0});
    CHECK(waypoints.size() == 2);
    CHECK(pass({95, 0}, waypoints) == kinetra::Vec2{200, 0});
    REQUIRE(waypoints.size() == 1);
    CHECK(pass({195, 0}, waypoints) == kinetra::Vec2{200, 0});
    CHECK(waypoints.empty());
    const dotio::FollowRoute pursue{10, true, 50, [](kinetra::Vec2, kinetra::Vec2) { return true; }};
    std::vector<kinetra::Vec2> curve{{100, 0}, {200, 0}};
    CHECK(pursue({0, 0}, curve) == kinetra::Vec2{50, 0});
    CHECK(pursue({120, 0}, curve) == kinetra::Vec2{170, 0});
    REQUIRE(curve.size() == 1);
    CHECK(pursue({195, 0}, curve) == kinetra::Vec2{200, 0});
    CHECK(curve.empty());
    std::vector<kinetra::Vec2> cells{{100, 0}, {200, 0}};
    CHECK(dotio::FollowRoute{10}({0, 0}, cells) == kinetra::Vec2{100, 0});
    static_assert(!std::is_constructible_v<dotio::FollowRoute, float, bool, float>);
    CHECK_THROWS_AS(dotio::FollowRoute(10, true, 50, kinetra::ClearTest{}), std::invalid_argument);
    CHECK(dotio::FollowRoute{10, false, 50, kinetra::ClearTest{}}({0, 0}, cells) == kinetra::Vec2{100, 0});

    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    enemy.line_of_sight = false;
    enter(enemy, AiState::pursue);
    const auto start = enemy.body.position;
    const kinetra::Vec2 near = start + kinetra::Vec2{5, 0}, far = cell_center(5, 2);
    enemy.route.follow({near, far});
    move_by_state(enemy);
    REQUIRE(enemy.route.following());
    CHECK(enemy.route.route().size() == 1);
    CHECK(*enemy.route.goal() == far);
    CHECK_MESSAGE(enemy.body.velocity.x < 0,
                  "The pursuer did not steer toward the waypoint after the one passed");
    enemy.body.velocity = {};
    enemy.route.follow({near});
    move_by_state(enemy);
    CHECK_MESSAGE(!enemy.route.following(), "Passing the last waypoint did not end the trip");
    CHECK_MESSAGE(enemy.body.velocity.x > 0,
                  "The pursuer did not steer toward the last waypoint as it passed it");
    enemy.body.velocity = {};
    move_by_state(enemy);
    CHECK(enemy.body.velocity == kinetra::Vec2{});
}

TEST_CASE("a pursuer whose target moved where no route leads keeps the route it had") {
    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    enemy.line_of_sight = false;
    enter(enemy, AiState::pursue);
    enemy.target = cell_center(5, 12);
    decide_by_state(enemy);
    REQUIRE(enemy.route.following());
    const std::vector<kinetra::Vec2> planned(enemy.route.route().begin(), enemy.route.route().end());
    CHECK(planned.back() == enemy.target);
    enemy.target = cell_center(0, 12);
    decide_by_state(enemy);
    REQUIRE_MESSAGE(enemy.route.following(), "A failed plan ended the pursuer's trip");
    CHECK(std::ranges::equal(enemy.route.route(), planned));
    CHECK(*enemy.route.goal() == planned.back());
    enemy.target = cell_center(6, 13);
    decide_by_state(enemy);
    REQUIRE(enemy.route.following());
    CHECK(*enemy.route.goal() == enemy.target);
}

TEST_CASE("a game tick runs all its systems and the enemies decide in every third one") {
    dotio::GameTick tick;
    CHECK(tick.all_enabled());
    static_assert(dotio::GameTick::size == 12);
    static_assert(std::remove_cvref_t<decltype(tick.system<4>())>::interval == 3);
    static_assert(std::is_same_v<std::remove_cvref_t<decltype(tick.system<5>())>, dotio::PassEnemies>);
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42);
    auto &enemy = wake(*world, 0, world->get_player().body.position + kinetra::Vec2{300, 0});
    enemy.weapon().start_cooldown(100);
    const dotio::TickInput input;
    kinetra::Vec2 aim = world->get_player().body.position;
    int decisions = 0;
    for (int update = 1; update <= 9; ++update) {
        CAPTURE(update);
        const kinetra::Vec2 before = enemy.body.position;
        dotio::TickContext context{*world, input, aim};
        tick.run(context);
        CHECK(context.decided == (update % 3 == 0));
        decisions += context.decided;
        CHECK(enemy.weapon().cooldown() == doctest::Approx(100 - float(decisions) * world->get_tick_rate()));
        CHECK(enemy.body.position != before);
    }
    CHECK(decisions == 3);
    dotio::GameTick fresh;
    for (int update = 1; update <= 3; ++update) {
        dotio::TickContext context{*world, input, aim};
        fresh.run(context);
        CHECK(context.decided == (update == 3));
    }
}

TEST_CASE("a seeded run with deaths reproduces its recorded characterization in the restart mode" *
          doctest::test_suite("long")) {
    Coverage coverage;
    const auto hash = scripted_run(42, 180, &coverage, dotio::Difficulty::hard);
    CHECK(coverage.resets == 17);
    CHECK(hash == 0x775e0d000c277bb5ull);
    const auto old = scripted_run(42, 180, &coverage, dotio::Difficulty::hard, take_cell_by_cell_routes);
    CHECK(coverage.resets == 17);
    CHECK(old == 0xb5535532ddd43c73ull);
}

TEST_CASE("a seeded game reproduces its recorded fingerprint" * doctest::test_suite("long")) {
    CHECK(scripted_run(42, 30) == 0x82889a2ae194adb5ull);
    CHECK(scripted_run(42, 30, nullptr, dotio::Difficulty::medium, take_cell_by_cell_routes) ==
          0x554d8d0ba828357aull);
    const auto cycled = [](dotio::Application &application) {
        for (std::size_t speed = 0; speed < kinetra::TimeControl::speeds.size(); ++speed)
            application.time().cycle_speed();
        REQUIRE(application.time().speed() == 1);
    };
    CHECK(scripted_run(42, 30, nullptr, dotio::Difficulty::medium, cycled) == 0x82889a2ae194adb5ull);
}

TEST_CASE("a seeded game with passing and path wander reproduces its recorded characterization" *
          doctest::test_suite("long")) {
    Coverage coverage;
    const auto first = scripted_run(6, 30, &coverage, dotio::Difficulty::hard);
    const auto second = scripted_run(12, 30, &coverage, dotio::Difficulty::hard);
    CAPTURE(coverage.waypoints);
    CAPTURE(coverage.passing_targets);
    CAPTURE(coverage.passing_events);
    CAPTURE(coverage.arrows);
    CAPTURE(coverage.bolts);
    CAPTURE(coverage.props);
    CHECK_MESSAGE((coverage.waypoints > 0 && coverage.passing_targets > 0 && coverage.passing_events > 0 &&
                   coverage.arrows > 0 && coverage.bolts > 0 && coverage.props > 0),
                  "The run must exercise every part its hash mixes");
    CHECK(first == 0xddaf5161ede1e12aull);
    CHECK(second == 0xd11158c4ec4186b7ull);
    const auto old = [&coverage](std::uint32_t seed) {
        return scripted_run(seed, 30, &coverage, dotio::Difficulty::hard, take_cell_by_cell_routes);
    };
    CHECK(old(7) == 0x6bff49f92dc53b1full);
    CHECK(old(8) == 0x93578d31953923full);
}

TEST_CASE("passing off and the passing system off give the same run" * doctest::test_suite("long")) {
    constexpr std::size_t pass_enemies = 5;
    REQUIRE(dotio::game_systems[pass_enemies].label == "PASS ENEMIES");
    const auto run = [](const std::function<void(dotio::Application &)> &prepare) {
        Coverage coverage;
        const auto hash = scripted_run(6, 30, &coverage, dotio::Difficulty::hard, prepare);
        return std::pair{hash, coverage.passing_events};
    };
    const auto setting_off =
        run([](dotio::Application &application) { application.simulation().set_passing(false); });
    const auto system_off =
        run([](dotio::Application &application) { application.game_tick().disable(pass_enemies); });
    const auto both_off = run([](dotio::Application &application) {
        application.simulation().set_passing(false);
        application.game_tick().disable(pass_enemies);
    });
    CHECK(setting_off.second == 0);
    CHECK(system_off == setting_off);
    CHECK(both_off == setting_off);
    CHECK(run({}).first == 0xddaf5161ede1e12aull);
    CHECK(setting_off.first != 0xddaf5161ede1e12aull);
}

TEST_CASE("without elites the seeded runs are those of before there were any (#479)" *
          doctest::test_suite("long")) {
    const auto no_elites = [](dotio::Application &application) {
        auto &settings = application.simulation().settings();
        settings.first_elite_share = settings.later_elite_share = 0;
    };
    const auto cell_by_cell = [no_elites](dotio::Application &application) {
        no_elites(application);
        take_cell_by_cell_routes(application);
    };
    Coverage coverage;
    CHECK(scripted_run(42, 180, &coverage, dotio::Difficulty::hard, no_elites) == 0xddc983ecc9c4ea74ull);
    CHECK(scripted_run(12, 30, &coverage, dotio::Difficulty::hard, no_elites) == 0x7c94ffeb2d0cd584ull);
    CHECK(scripted_run(42, 180, &coverage, dotio::Difficulty::hard, cell_by_cell) == 0xb4cfe9d66b94bfddull);
    CHECK(scripted_run(7, 30, &coverage, dotio::Difficulty::hard, cell_by_cell) == 0x6ba8cd83429dc836ull);
    CHECK(scripted_run(8, 30, &coverage, dotio::Difficulty::hard, cell_by_cell) == 0x8e16f4c83013cf2aull);
}

TEST_CASE("two worlds keep their own grids") {
    auto first = std::make_unique<dotio::Simulation>();
    auto second = std::make_unique<dotio::Simulation>();
    first->initialize(42);
    second->initialize(43);
    const auto before = second->grid().cell(80, 80);
    bool different = false;
    for (int row = 0; row < dotio::Grid::rows; ++row)
        for (int column = 0; column < dotio::Grid::columns; ++column)
            different |= first->grid().cell(row, column) != second->grid().cell(row, column);
    CHECK_MESSAGE(different, "Two seeds gave two worlds the same grid");
    first->grid().set_cell(80, 80, 1 - first->grid().cell(80, 80));
    first->initialize(44);
    CHECK_MESSAGE(second->grid().cell(80, 80) == before, "One world changed the grid of another");
    for (int row = 0; row < dotio::Grid::rows; ++row)
        for (int column = 0; column < dotio::Grid::columns; ++column)
            REQUIRE(second->grid().cell(row, column) == second->terrain_cell(row, column));
}

TEST_CASE("crates interact with actors and streaming keeps geometry continuous across rebases") {
    dotio::Simulation world;
    world.initialize(42);
    const auto initial_offset = world.world_offset();
    auto &player = world.get_player();
    const auto first = cells_of(world.grid());
    REQUIRE_MESSAGE(!world.get_objects().empty(), "No physics objects generated");
    const auto crate = world.get_objects().front().body;
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    player.body.position = {crate.position.x - crate.radius - player.body.radius + 2, crate.position.y};
    player.body.velocity = {4, 0};
    world.update_objects(1);
    CHECK_MESSAGE(world.get_objects().front().body.velocity.x > 0, "Player cannot push crate");
    auto &enemy = world.get_enemies()[0];
    enemy.is_active = true;
    enemy.body.position = {crate.position.x + 60, crate.position.y};
    world.add_bolt({crate.position.x - 80, crate.position.y}, {160, 0});
    world.update_bolts(1);
    CHECK_MESSAGE((enemy.is_active && !world.get_bolts()[0].is_active),
                  "Crate failed to intercept projectile");
    enemy.is_active = false;
    player.body.position = {crate.position.x + 60, crate.position.y};
    player.health = 100;
    world.add_arrow({crate.position.x - 80, crate.position.y}, {160, 0});
    world.update_arrows(1, false);
    CHECK_MESSAGE((player.health == 100 && !world.get_arrows()[0].is_active),
                  "Crate failed to shield player");
    const auto moving = world.get_objects().front().body.position;
    player.body.position = {8050, 8050};
    player.body.velocity = {};
    world.update_objects(1);
    CHECK_MESSAGE(world.get_objects().front().body.position.x > moving.x, "Released crate did not move");
    for (const float coordinate : {11250.f, 11250.f, 3250.f, 3250.f, 3250.f, 3250.f}) {
        player.body.position = {coordinate, coordinate};
        const auto absolute = player.body.position + world.world_offset();
        const auto old_position = player.body.position;
        const auto old_ghost = world.get_ghost().body.position;
        const auto shift = world.stream_around_player();
        CHECK_MESSAGE(shift != kinetra::Vec2{}, "Streaming window did not advance");
        CHECK_MESSAGE(player.body.position + world.world_offset() == absolute,
                      "Streaming changed absolute player position");
        CHECK_MESSAGE(world.get_ghost().body.position == old_ghost - shift,
                      "Streaming failed to rebase camera");
        CHECK_MESSAGE(player.body.position != old_position, "Local origin was not rebased");
        for (const auto &resident : world.get_enemies())
            CHECK_MESSAGE(!resident.route.following(), "Streaming retained stale navigation path");
        for (int row = 0; row < dotio::Grid::rows; ++row)
            for (int col = 0; col < dotio::Grid::columns; ++col)
                CHECK_MESSAGE(world.grid().cell(row, col) == world.terrain_cell(row, col),
                              "Streamed collision and terrain geometry diverged");
    }
    CHECK_MESSAGE(world.world_offset().x < initial_offset.x, "Negative world exploration did not stream");
    player.body.position = kinetra::Vec2{8050, 8050} - world.world_offset();
    world.stream_around_player();
    CHECK_MESSAGE(world.world_offset() == initial_offset, "Return trip did not recover original window");
    CHECK_MESSAGE(cells_of(world.grid()) == first, "Revisited world geometry changed");
    int solid = 0;
    for (int cell : first)
        solid += cell != 0;
    CHECK_MESSAGE((solid > int(first.size() / 4) && solid < int(first.size() * 3 / 4)),
                  "Generated world lacks shelter walls");
    for (int district = -2; district <= 2; ++district) {
        int horizontal = 0, vertical = 0;
        for (int cell = 0; cell < 32; ++cell) {
            horizontal += !world.grid().terrain_cell(42, district * 32 - 1, cell) &&
                          !world.grid().terrain_cell(42, district * 32, cell);
            vertical += !world.grid().terrain_cell(42, cell, district * 32 - 1) &&
                        !world.grid().terrain_cell(42, cell, district * 32);
        }
        CHECK_MESSAGE((horizontal >= 4 && vertical >= 4), "District edge lacks alternate exits");
    }
    for (int i = 0; i < 64; ++i) {
        const auto cell = world.grid().generate_grid_entry({150, 150}, world.behavior_random());
        CHECK_MESSAGE((cell.row >= 0 && cell.row < dotio::Grid::rows && cell.column >= 0 &&
                       cell.column < dotio::Grid::columns && !world.grid().cell(cell.row, cell.column)),
                      "Edge wander target escaped streamed raster");
    }
    open_map(world.grid());
}

TEST_CASE("bolts hit enemies within their combined radii including moving targets") {
    {
        auto matching = fixture();
        auto &target = matching->get_enemies()[0];
        target.body.position = {575.0001f, 550};
        matching->update_enemies(0, false);
        target.body.position += kinetra::Vec2{599.9998f, 0};
        matching->add_bolt({550, 550}, {600, 0});
        matching->update_bolts(1);
        CHECK_MESSAGE(!target.is_active, "Co-moving bullet tunneled through enemy at tiny relative speed");
    }
    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    enemy.body.position = {850, 574};
    world->add_bolt({550, 550}, {600, 0});
    world->update_bolts(1);
    CHECK_MESSAGE(!enemy.is_active, "Visible bullet edge passed through enemy");
    enemy.reset();
    enemy.body.position = {850, 576};
    world->add_bolt({550, 550}, {600, 0});
    world->update_bolts(1);
    CHECK_MESSAGE(enemy.is_active, "Bullet outside combined radii caused a hit");
    enemy.body.position = {850, 450};
    world->update_enemies(0, false);
    enemy.body.position = {850, 650};
    world->add_bolt({550, 550}, {600, 0});
    world->update_bolts(1);
    CHECK_MESSAGE(!enemy.is_active, "Enemy crossing bullet trajectory was missed");
}

TEST_CASE("the debug menu toggles a row once per click at every size") {
    kinetra::DebugMenu menu;
    bool enabled = false;
    const std::vector<kinetra::DebugEntry> entries{kinetra::debug_check("TEST", enabled, 0)};
    for (const auto viewport : {kinetra::Vec2{1280, 800}, kinetra::Vec2{200, 150}}) {
        kinetra::SyntheticInput input;
        menu.visible = true;
        input.move_to(menu.row_point(viewport, 0));
        const bool before = enabled;
        CHECK_MESSAGE(
            (menu.update(input.press_button(kinetra::MouseButton::left).next_frame(), viewport, entries) &&
             enabled != before),
            "Debug menu resize/picking failed");
        CHECK_MESSAGE((menu.update(input.next_frame(), viewport, entries) && enabled != before),
                      "Held click toggled option repeatedly");
        input.release_button(kinetra::MouseButton::left);
    }
}

TEST_CASE("debug teleport accepts only free targets in range and keeps absolute coordinates") {
    dotio::Application application(42);
    kinetra::Camera2D camera;
    application.advance(1.0 / 60, {}, camera);
    auto &player = application.simulation().get_player();
    for (auto &enemy : application.simulation().get_enemies())
        enemy.is_active = false;
    open_map(application.simulation().grid());
    const auto original = player.body.position;
    dotio::Commands commands;
    commands.teleport = true;
    commands.teleport_target = dotio::to_world({8150, 8050});
    application.advance(0, commands, camera);
    CHECK_MESSAGE(player.body.position == original, "Teleport accepted outside debug mode");
    open_map(application.simulation().grid());
    application.debug = true;
    application.ghost = true;
    application.simulation().get_ghost().body.position = player.body.position;
    application.time().set_paused(true);
    player.body.velocity = {4, 5};
    application.advance(0, commands, camera);
    CHECK_MESSAGE(
        (player.body.position == kinetra::Vec2{8150, 8050} && player.body.velocity == kinetra::Vec2{}),
        "Paused debug teleport failed");
    application.simulation().grid().set_cell(80, 82, 1);
    commands.teleport_target = dotio::to_world({8190, 8050});
    application.advance(0, commands, camera);
    CHECK_MESSAGE((player.body.position == kinetra::Vec2{8150, 8050}),
                  "Teleport accepted circle overlapping wall");
    commands.teleport_target = dotio::to_world({100000000, 550});
    application.advance(0, commands, camera);
    CHECK_MESSAGE((player.body.position == kinetra::Vec2{8150, 8050}),
                  "Teleport accepted outside supported coordinate range");
    bool teleported = false;
    const auto offset = application.simulation().world_offset();
    for (int row = 75; row < 85 && !teleported; ++row)
        for (int col = -20; col < -1 && !teleported; ++col) {
            const kinetra::Vec2 target{(float(col) + 0.5f) * 100, (float(row) + 0.5f) * 100};
            if (!application.teleport_clear(target, player.body.radius))
                continue;
            commands.teleport_target = dotio::to_world(target);
            application.simulation().get_ghost().body.position = target;
            application.advance(0, commands, camera);
            CHECK_MESSAGE(player.body.position + application.simulation().world_offset() == target + offset,
                          "Distant paused teleport lost absolute coordinates");
            teleported = true;
        }
    CHECK_MESSAGE(teleported, "No free distant Ghost destination found");
    open_map(application.simulation().grid());
}

namespace {
std::vector<std::string> menu_labels(dotio::Application &application) {
    std::vector<std::string> labels;
    for (const auto &row : application.debug_entries())
        labels.push_back(row.label);
    return labels;
}

kinetra::DebugEntry menu_row(dotio::Application &application, std::string_view label) {
    for (auto &row : application.debug_entries())
        if (row.label == label)
            return row;
    FAIL("The debug menu has no row " << label);
    return {};
}
}

TEST_CASE(
    "the debug menu starts with the simulation section, zoom and ghost camera in it, and ends with reset") {
    dotio::Application application(42);
    CHECK(menu_labels(application) == std::vector<std::string>{"SIMULATION", "RUNNING", "SINGLE TICK", "UPS",
                                                               "FPS", "INVULNERABLE", "ZOOM", "GHOST CAMERA",
                                                               "LAYERS", "ENEMIES", "SPAWNING", "SYSTEMS",
                                                               "RESET PARAMETERS"});
    const auto ghost = menu_row(application, "GHOST CAMERA");
    CHECK((ghost.kind == kinetra::DebugEntryKind::check && ghost.depth == 1 && !ghost.active()));
    ghost.action();
    CHECK(application.ghost);
    CHECK(menu_row(application, "ZOOM").depth == 1);
    CHECK_MESSAGE(menu_row(application, "RESET PARAMETERS").rule_above, "a rule sets RESET PARAMETERS apart");
    open_map(application.simulation().grid());
}

TEST_CASE("a new game has no layer on and the parts of forces and aids selected except all bodies") {
    dotio::Application application(42);
    using dotio::Layer;
    for (std::size_t index = 0; index < dotio::layer_count; ++index) {
        const auto layer = static_cast<Layer>(index);
        CAPTURE(index);
        const bool part_on =
            layer != Layer::all_bodies &&
            (dotio::parent_layer(layer) == Layer::forces || dotio::parent_layer(layer) == Layer::aids) &&
            dotio::Layers::is_part(layer);
        CHECK(application.layers.selected(layer) == part_on);
        CHECK_FALSE(application.layers.shows(layer));
    }
    CHECK(application.layers == dotio::starting_layers);
    CHECK_FALSE((application.statistics || application.frame_times));
    open_map(application.simulation().grid());
}

TEST_CASE("the layers section lists every layer and part in its order and depth when all are on") {
    dotio::Application application(42);
    application.layers = dotio::Layers::all();
    menu_row(application, "LAYERS").action();
    const auto rows = application.debug_entries();
    const std::vector<std::pair<std::string, int>> expected{
        {"VELOCITY", 1},  {"FORCES", 1},     {"STATE", 2},     {"PASSING", 2},          {"SEPARATION", 2},
        {"RESULT", 2},    {"AIDS", 1},       {"ENCOUNTER", 2}, {"WANTED", 2},           {"TRAIL", 2},
        {"SENSING", 2},   {"ALL BODIES", 2}, {"PATHS", 1},     {"WANDER", 2},           {"PURSUE", 2},
        {"KAMIKAZE", 2},  {"RECOVERY", 2},   {"PLAN", 1},      {"COLLISION SHAPES", 1}, {"ACTIVE AGENTS", 1},
        {"AI STATES", 1}, {"HIDING HITS", 1}};
    REQUIRE(expected.size() == dotio::layer_count);
    REQUIRE(rows.size() >= 2 + expected.size());
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &row = rows[2 + index];
        CAPTURE(index);
        CHECK(row.label == expected[index].first);
        CHECK(row.depth == expected[index].second);
        CHECK((row.kind == kinetra::DebugEntryKind::check && row.active()));
        auto after = dotio::Layers::all();
        after.deselect(static_cast<dotio::Layer>(index));
        row.action();
        CHECK(application.layers == after);
        row.action();
    }
    for (const auto &row : rows)
        if (row.depth > 0 && row.kind == kinetra::DebugEntryKind::check && row.label != "RUNNING") {
            const bool plain = row.label == "FORCES" || row.label == "AIDS" || row.label == "PATHS" ||
                               row.label == "ALL BODIES" || row.label == "AI STATES";
            CAPTURE(row.label);
            CHECK(row.swatch.has_value() == !plain);
        }
    open_map(application.simulation().grid());
}

TEST_CASE("the layers section lists paths with unchecked parts in their state colors while it is on") {
    dotio::Application application(42);
    menu_row(application, "LAYERS").action();
    CHECK(menu_labels(application) ==
          std::vector<std::string>{"SIMULATION", "LAYERS", "VELOCITY", "FORCES", "AIDS", "PATHS", "PLAN",
                                   "COLLISION SHAPES", "ACTIVE AGENTS", "AI STATES", "HIDING HITS", "ENEMIES",
                                   "SPAWNING", "SYSTEMS", "RESET PARAMETERS"});
    const auto forces = menu_row(application, "FORCES");
    CHECK_FALSE(forces.swatch);
    forces.action();
    CHECK(application.layers.selected(dotio::Layer::forces));
    {
        const auto labels = menu_labels(application);
        CHECK(std::vector<std::string>(labels.begin() + 4, labels.begin() + 8) ==
              std::vector<std::string>{"STATE", "PASSING", "SEPARATION", "RESULT"});
        for (const auto &[label, color] : {std::pair{"STATE", dotio::layer_color::state_force},
                                           std::pair{"PASSING", dotio::layer_color::passing_force},
                                           std::pair{"SEPARATION", dotio::layer_color::separation_force},
                                           std::pair{"RESULT", dotio::layer_color::result_force}}) {
            CAPTURE(label);
            const auto row = menu_row(application, label);
            CHECK((row.kind == kinetra::DebugEntryKind::check && row.depth == 2 && row.active()));
            REQUIRE(row.swatch);
            CHECK((row.swatch->r == color.r && row.swatch->g == color.g && row.swatch->b == color.b));
        }
        menu_row(application, "RESULT").action();
        CHECK_FALSE(application.layers.selected(dotio::Layer::result_force));
        CHECK((application.layers.selected(dotio::Layer::forces) &&
               application.layers.selected(dotio::Layer::state_force) &&
               application.layers.selected(dotio::Layer::passing_force) &&
               application.layers.selected(dotio::Layer::separation_force)));
        menu_row(application, "RESULT").action();
        menu_row(application, "FORCES").action();
        CHECK(menu_labels(application)[4] == "AIDS");
        CHECK(application.layers.selected(dotio::Layer::result_force));
    }
    menu_row(application, "PATHS").action();
    REQUIRE(application.layers.selected(dotio::Layer::paths));
    CHECK_MESSAGE((!application.layers.selected(dotio::Layer::wander_paths) &&
                   !application.layers.selected(dotio::Layer::pursue_paths) &&
                   !application.layers.selected(dotio::Layer::kamikaze_paths) &&
                   !application.layers.selected(dotio::Layer::recover_paths)),
                  "switching PATHS on switched its parts on");
    const auto labels = menu_labels(application);
    CHECK(std::vector<std::string>(labels.begin() + 6, labels.begin() + 10) ==
          std::vector<std::string>{"WANDER", "PURSUE", "KAMIKAZE", "RECOVERY"});
    const auto pursue = menu_row(application, "PURSUE");
    CHECK((pursue.kind == kinetra::DebugEntryKind::check && pursue.depth == 2));
    REQUIRE(pursue.swatch);
    CHECK((pursue.swatch->r == dotio::state_color::pursue.r &&
           pursue.swatch->g == dotio::state_color::pursue.g));
    pursue.action();
    CHECK(application.layers.selected(dotio::Layer::pursue_paths));
    menu_row(application, "HIDING HITS").action();
    CHECK(application.layers.selected(dotio::Layer::hiding_hits));
    open_map(application.simulation().grid());
}

TEST_CASE("the enemies and spawning sections change the world's balance within their limits") {
    dotio::Application application(42);
    auto &world = application.simulation();
    const auto preset = world.difficulty_settings();
    menu_row(application, "ENEMIES").action();
    CHECK(menu_labels(application) ==
          std::vector<std::string>{"SIMULATION",      "LAYERS",        "ENEMIES",        "WANDER",
                                   "MOVE SPEED",      "FIRE INTERVAL", "ARROW SPEED",    "PREDICTION",
                                   "PURSUIT CYCLES",  "HITS",          "WANDER FORCE",   "ATTACK FORCE",
                                   "PURSUE FORCE",    "RECOVER FORCE", "KAMIKAZE FORCE", "HUNT FORCE",
                                   "STRENGTH",        "PASSING",       "SPAWNING",       "SYSTEMS",
                                   "RESET PARAMETERS"});
    CHECK(menu_row(application, "WANDER").value() == "STEERING");
    menu_row(application, "WANDER").action();
    menu_row(application, "PATH").action();
    CHECK(world.enemy_tuning().wander == dotio::WanderMode::path);
    CHECK(menu_row(application, "WANDER").value() == "PATH");
    CHECK_MESSAGE(menu_labels(application).size() == 21, "choosing a value closes the list");
    const auto passing = menu_row(application, "PASSING");
    CHECK((passing.kind == kinetra::DebugEntryKind::check && passing.depth == 1 && !passing.active()));
    passing.action();
    CHECK(world.passing());

    menu_row(application, "MOVE SPEED").increase();
    CHECK(world.difficulty_settings().movement_multiplier ==
          doctest::Approx(preset.movement_multiplier * 1.25f));
    menu_row(application, "HITS").increase();
    CHECK(world.difficulty_settings().enemy_hits == preset.enemy_hits + 1);
    menu_row(application, "KAMIKAZE FORCE").decrease();
    CHECK(world.enemy_tuning().kamikaze_force == doctest::Approx(1.25f));
    CHECK(menu_row(application, "STRENGTH").value() == "0");
    menu_row(application, "STRENGTH").increase();
    CHECK(world.enemy_tuning().strength == 1);
    for (const char *label : {"MOVE SPEED", "FIRE INTERVAL", "ARROW SPEED", "PREDICTION", "PURSUIT CYCLES",
                              "HITS", "WANDER FORCE", "ATTACK FORCE", "PURSUE FORCE", "RECOVER FORCE",
                              "KAMIKAZE FORCE", "HUNT FORCE", "STRENGTH"})
        for (const bool up : {true, false}) {
            for (int click = 0; click < 200; ++click)
                up ? menu_row(application, label).increase() : menu_row(application, label).decrease();
            CAPTURE(label);
            CAPTURE(up);
            CHECK_NOTHROW(dotio::validate(world.difficulty_settings()));
            CHECK_NOTHROW(dotio::validate(world.enemy_tuning()));
        }
    menu_row(application, "SPAWNING").action();
    for (const char *label : {"ACTIVE LIMIT", "SPAWN RATE", "CROWD LOAD", "SPACING"})
        for (const bool up : {true, false}) {
            for (int click = 0; click < 200; ++click)
                up ? menu_row(application, label).increase() : menu_row(application, label).decrease();
            CAPTURE(label);
            CHECK_NOTHROW(dotio::validate(world.difficulty_settings()));
        }
    CHECK(world.difficulty_settings().active_spawn_limit == dotio::tuning_step::smallest_spawn_limit);

    application.ups = 240;
    menu_row(application, "RESET PARAMETERS").action();
    CHECK(world.difficulty_settings() == preset);
    CHECK(world.enemy_tuning() == dotio::EnemyTuning{});
    CHECK_FALSE(world.passing());
    CHECK(application.ups == dotio::Application::real_time_ups);
    open_map(application.simulation().grid());
}

TEST_CASE("a change of UPS draws the movers where they are, not a tick back") {
    dotio::Application application(42);
    open_map(application.simulation().grid());
    kinetra::Camera2D camera;
    dotio::Commands right;
    right.direction = {1, 0};
    application.advance(0, right, camera);
    application.advance(5.5 / 60, right, camera);
    REQUIRE((application.before_tick()[0] && application.after_tick()[0]));
    REQUIRE(application.before_tick()[0]->x != application.after_tick()[0]->x);
    application.ups = dotio::Application::real_time_ups / 2;
    application.advance(0, right, camera);
    REQUIRE(application.ticks_run() == 0);
    REQUIRE(application.interpolation() == 0);
    const auto drawn = application.moving_positions();
    CHECK_MESSAGE((application.before_tick() == drawn && application.after_tick() == drawn),
                  "After a change of UPS the movers were drawn behind their simulated positions");
}

TEST_CASE("the UPS, the tick limit and a single tick decide how many updates a frame runs") {
    dotio::Application application(42);
    for (auto &enemy : application.simulation().get_enemies())
        enemy.is_active = false;
    open_map(application.simulation().grid());
    kinetra::Camera2D camera;
    auto &player = application.simulation().get_player();
    dotio::Commands right;
    right.direction = {1, 0};
    const auto origin = player.body.position;
    const auto travelled = [&](std::uint64_t ups) {
        open_map(application.simulation().grid());
        application.ups = ups;
        player.body.position = origin;
        player.body.velocity = {};
        for (int frame = 0; frame < 12; ++frame)
            application.advance(1.0 / 60, right, camera);
        return player.body.position.x - origin.x;
    };
    const float normal = travelled(60);
    REQUIRE(normal > 0);
    CHECK_MESSAGE(travelled(30) < normal * 0.75f, "half the UPS did not slow the world down");
    CHECK_MESSAGE(travelled(120) > normal * 1.5f, "double the UPS did not speed the world up");
    application.tick_limit = 2;
    application.ups = 6000;
    application.advance(1.0 / 60, right, camera);
    CHECK(application.ticks_run() == 2);
    application.tick_limit = dotio::Application::default_tick_limit;
    application.ups = 0;
    CHECK_THROWS_AS(application.advance(1.0 / 60, right, camera), std::invalid_argument);

    open_map(application.simulation().grid());
    player.body.position = origin;
    application.ups = dotio::Application::real_time_ups;
    application.time().set_paused(true);
    player.body.velocity = {};
    const auto standing = player.body.position;
    application.advance(1.0, right, camera);
    CHECK_MESSAGE(player.body.position == standing, "a paused world moved");
    application.time().set_paused(false);
    menu_row(application, "SINGLE TICK").action();
    CHECK_MESSAGE(application.paused(), "a single tick pauses a running world");
    application.advance(1.0, right, camera);
    const auto after_tick = player.body.position;
    CHECK_MESSAGE(after_tick != standing, "the single tick did not run");
    application.advance(1.0, right, camera);
    CHECK_MESSAGE(player.body.position == after_tick, "more than one tick ran");
    CHECK_FALSE(menu_row(application, "RUNNING").active());
    menu_row(application, "RUNNING").action();
    CHECK_FALSE(application.paused());
    open_map(application.simulation().grid());
}

std::pair<std::uint64_t, int> timed_fight(int ticks,
                                          const std::function<void(kinetra::TimeControl &)> &prepare) {
    dotio::Application application(42);
    application.ups = 64;
    prepare(application.time());
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&hash](double value) {
        hash = (hash ^ std::uint64_t(std::int64_t(std::llround(value * 64)))) * 1099511628211ull;
    };
    int ran = 0, frames = 0;
    while (ran < ticks) {
        const float angle = float(ran) * 0.01f;
        dotio::Commands commands;
        commands.direction = {std::cos(angle), std::sin(angle)};
        commands.shoot = ran % 30 < 15;
        commands.aim = camera.position + kinetra::Vec2{std::cos(angle * 3), std::sin(angle * 3)} * 10.f;
        application.advance(1.0 / 64, commands, camera);
        ++frames;
        REQUIRE(application.ticks_run() <= 1);
        if (application.ticks_run() == 0)
            continue;
        ++ran;
        const auto &player = application.simulation().get_player();
        mix(player.body.position.x);
        mix(player.body.position.y);
        mix(player.health);
        mix(player.kills);
        for (const auto &enemy : application.simulation().get_enemies())
            if (enemy.is_active) {
                mix(enemy.body.position.x);
                mix(enemy.body.position.y);
                mix(fingerprint_code(state_of(enemy)));
            }
    }
    return {hash, frames};
}

TEST_CASE("slow motion plays the fight of real time in more frames" * doctest::test_suite("long")) {
    constexpr int ticks = 20 * 60;
    const auto real_time = timed_fight(ticks, [](kinetra::TimeControl &) {});
    REQUIRE(real_time.second == ticks);
    for (std::size_t slower = 1; slower < kinetra::TimeControl::speeds.size(); ++slower) {
        CAPTURE(slower);
        const auto slowed = timed_fight(ticks, [slower](kinetra::TimeControl &time) {
            for (std::size_t step = 0; step < slower; ++step)
                time.slower();
        });
        CHECK(slowed.first == real_time.first);
        CHECK(slowed.second == ticks << slower);
    }
}

TEST_CASE("a held key moves the player on a stepped tick as on a running one") {
    const auto start = [] {
        auto application = std::make_unique<dotio::Application>(42);
        for (auto &enemy : application->simulation().get_enemies())
            enemy.is_active = false;
        open_map(application->simulation().grid());
        application->ups = 64;
        return application;
    };
    kinetra::Camera2D camera;
    dotio::Commands right;
    right.direction = {1, 0};
    auto running = start();
    running->advance(1.0 / 64, right, camera);
    REQUIRE(running->ticks_run() == 1);
    auto stepped = start();
    const auto origin = stepped->simulation().get_player().body.position;
    stepped->time().set_paused(true);
    stepped->advance(1.0, right, camera);
    CHECK_MESSAGE(stepped->simulation().get_player().body.position == origin,
                  "a held key moved a paused player");
    stepped->time().request_step();
    stepped->advance(1.0, right, camera);
    CHECK(stepped->ticks_run() == 1);
    CHECK(stepped->simulation().get_player().body.position ==
          running->simulation().get_player().body.position);
    CHECK(stepped->paused());
}

TEST_CASE("the zoom row zooms within the limits of the current mode") {
    dotio::Application application(42);
    kinetra::Camera2D camera;
    camera.pixels_per_unit = dotio::initial_zoom;
    application.debug = true;
    application.advance(0, {}, camera);
    CHECK(menu_row(application, "ZOOM").value() == "25");
    menu_row(application, "ZOOM").decrease();
    application.advance(0, {}, camera);
    CHECK(camera.pixels_per_unit == doctest::Approx(25 / kinetra::zoom_factor));
    application.debug = false;
    application.advance(0, {}, camera);
    CHECK_MESSAGE(camera.pixels_per_unit == dotio::zoom_limits.minimum, "leaving debug mode clamps the zoom");
    open_map(application.simulation().grid());
}

TEST_CASE("the debug camera detaches from the player while WASD keeps moving the player") {
    dotio::Application application(42);
    for (auto &enemy : application.simulation().get_enemies())
        enemy.is_active = false;
    kinetra::Camera2D camera;
    auto &player = application.simulation().get_player();
    const auto start = player.body.position;
    dotio::Commands commands;
    commands.camera_pan = {1, 0};
    application.advance(1.0 / 60, commands, camera);
    CHECK_MESSAGE((player.body.position == start && !application.ghost), "Arrows moved player outside debug");
    application.debug = true;
    application.ghost = true;
    application.simulation().get_ghost().body.position = player.body.position;
    application.time().set_paused(true);
    application.advance(1.0 / 60, commands, camera);
    CHECK_MESSAGE(
        (application.ghost && camera.position.x > dotio::to_world(start).x && player.body.position == start),
        "Debug arrows did not detach camera while paused");
    const auto detached = camera.position;
    commands = {};
    commands.direction = {1, 0};
    application.time().set_paused(false);
    application.advance(1.0 / 60, commands, camera);
    CHECK_MESSAGE((player.body.position == start && camera.position.x > detached.x),
                  "WASD stopped controlling player with detached camera");
    application.debug = false;
    application.advance(0, {}, camera);
    CHECK_MESSAGE((!application.ghost && camera.position.x == dotio::to_world(player.body.position).x),
                  "Disabling debug did not restore player camera");
}

TEST_CASE("pause and Ghost work and long play keeps finite state") {
    dotio::Application application{42};
    kinetra::Camera2D camera;
    auto &player = application.simulation().get_player();
    const auto start = player.body.position;
    dotio::Commands commands;
    application.time().set_paused(true);
    commands.direction = {1, 0};
    application.advance(1, commands, camera);
    CHECK_MESSAGE(player.body.position == start, "Pause advanced game");
    commands = {};
    application.debug = application.ghost = true;
    application.simulation().get_ghost().body.position = start;
    commands.camera_pan = {1, 0};
    application.advance(0.1, commands, camera);
    CHECK_MESSAGE((application.ghost && player.body.position == start &&
                   application.simulation().get_ghost().body.position != start),
                  "Ghost must move while player is paused");
    application.time().set_paused(false);
    application.ghost = false;
    for (int frame = 0; frame < 180; ++frame) {
        commands = {};
        commands.direction = {frame % 60 < 30 ? 1.f : -1.f, 0};
        commands.shoot = true;
        commands.aim = dotio::to_world(player.body.position + kinetra::Vec2{500, 0});
        application.advance(1.0 / 60, commands, camera);
        CHECK_MESSAGE((std::isfinite(player.body.position.x) && std::isfinite(player.body.position.y)),
                      "Nonfinite player pose");
        for (auto &enemy : application.simulation().get_enemies())
            if (enemy.is_active)
                CHECK_MESSAGE((std::isfinite(enemy.body.position.x) && std::isfinite(enemy.body.position.y) &&
                               std::isfinite(enemy.body.velocity.x) && std::isfinite(enemy.body.velocity.y)),
                              "Nonfinite enemy state");
    }
}

TEST_CASE("fuzzy spawn rates fall continuously with crowding") {
    CHECK_MESSAGE((dotio::Fuzzy::spawn_rate(0) == 1 && dotio::Fuzzy::spawn_rate(3) == 0.25f &&
                   dotio::Fuzzy::spawn_rate(5) == 0 && dotio::Fuzzy::spawn_rate(100) == 0),
                  "Fuzzy spawn rules lost sparse/occupied/crowded outputs");
    float previous = 1;
    for (int step = 0; step <= 100; ++step) {
        const float rate = dotio::Fuzzy::spawn_rate(float(step) / 10.f);
        CHECK_MESSAGE((rate >= 0 && rate <= previous && previous - rate < 0.1f),
                      "Fuzzy spawn rate is discontinuous or increases with crowding");
        previous = rate;
    }
}

TEST_CASE("spawned enemies stay outside the view and spaced and only difficulty changes their number") {
    CHECK_MESSAGE(population(0.125f, 100) == population(0.125f, 1),
                  "Spawn population depends on health or mana");
    CHECK_MESSAGE(std::abs(int(population(0.125f, 100).size()) - int(population(0.03125f, 100).size())) <= 3,
                  "Spawn pacing changes substantially with frame rate");
    const auto easy = population(0.125f, 100).size();
    const auto medium = population(0.125f, 100, {1120, 700}, dotio::Difficulty::medium).size();
    const auto hard = population(0.125f, 100, {1120, 700}, dotio::Difficulty::hard).size();
    CHECK_MESSAGE((easy < medium && medium < hard), "Difficulty did not increase actual spawn population");
    population(0.125f, 100, {1120, 700}, dotio::Difficulty::easy, 120);
    population(0.125f, 100, {700, 1120});
}

TEST_CASE("paused frames and a crowded player area spawn no new enemies") {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42, dotio::Difficulty::easy);
    const auto center = world->get_player().body.position;
    for (int frame = 0; frame < 1000; ++frame)
        world->stream_enemies(center, {640, 400}, {5760, 3600}, {8000, 5000}, 0);
    for (const auto &enemy : world->get_enemies())
        CHECK_MESSAGE(!enemy.is_active, "Paused/render-only frames created enemies");
    for (int i = 0; i < 5; ++i) {
        auto &enemy = world->get_enemies()[static_cast<std::size_t>(i)];
        enemy.body.position = center + kinetra::Vec2{float(100 + i * 50), 0};
        enemy.is_active = true;
    }
    for (int second = 0; second < 120; ++second)
        world->stream_enemies(center, {640, 400}, {5760, 3600}, {8000, 5000}, 1);
    int count = 0;
    for (const auto &enemy : world->get_enemies())
        count += enemy.is_active;
    CHECK_MESSAGE(count == 5, "Crowded player area continued receiving new enemies");
}

TEST_CASE("difficulty sets enemy hit points and the spawn range grows with survival time") {
    for (auto difficulty : {dotio::Difficulty::easy, dotio::Difficulty::medium, dotio::Difficulty::hard}) {
        auto world = std::make_unique<dotio::Simulation>();
        world->initialize(42, difficulty);
        open_map(world->grid());
        auto &enemy = world->get_enemies()[0];
        enemy.reset();
        enemy.body.position = {850, 550};
        world->get_player().body.position = {550, 550};
        world->get_player().health = 50;
        const int kills = world->get_player().kills;
        const int hits = dotio::settings_for(difficulty).enemy_hits;
        for (int shot = 1; shot <= hits; ++shot) {
            world->add_bolt({550, 550}, {600, 0});
            world->update_bolts(1);
            CHECK_MESSAGE((enemy.is_active == (shot < hits) && enemy.hits_remaining == hits - shot),
                          "Difficulty hit points do not consume exactly one hit per bolt");
            CHECK_MESSAGE(world->get_player().kills == kills + (shot == hits),
                          "A nonlethal hit awarded a kill or lethal hit lost reward");
        }
        enemy.reset();
        CHECK_MESSAGE(enemy.hits_remaining == hits, "Reused enemy retained previous damage");
        const kinetra::Vec2 normal{640, 400}, active{5760, 3600}, retained{8000, 5000};
        const auto initial = world->spawn_half(normal, active);
        CHECK_MESSAGE(initial == normal * 1.75f, "Initial spawn range changed");
        world->stream_enemies(world->get_player().body.position, normal, active, retained, 150);
        const auto middle = world->spawn_half(normal, active);
        CHECK_MESSAGE(middle == (initial + active) * 0.5f, "Spawn range did not grow linearly");
        world->stream_enemies(world->get_player().body.position, normal, active, retained, 0);
        CHECK_MESSAGE(world->spawn_half(normal, active) == middle, "Paused time expands spawn range");
        world->stream_enemies(world->get_player().body.position, normal, active, retained, 150);
        CHECK_MESSAGE(world->spawn_half(normal, active) == active,
                      "Five minutes did not reach active debug range");
        world->stream_enemies(world->get_player().body.position, normal, active, retained, 1000);
        CHECK_MESSAGE(world->spawn_half(normal, active) == active,
                      "Spawn range exceeded debug activity bounds");
        world->reset();
        CHECK_MESSAGE((world->survival_seconds() == 0 && world->spawn_half(normal, active) == initial),
                      "New life retained survival progression");
    }
}

TEST_CASE("harder difficulties fire more and move and pursue more aggressively") {
    const auto easy = encounter(dotio::Difficulty::easy), medium = encounter(dotio::Difficulty::medium),
               hard = encounter(dotio::Difficulty::hard);
    CHECK_MESSAGE((easy.shots < hard.shots && easy.speed < medium.speed && medium.speed < hard.speed &&
                   easy.acceleration < medium.acceleration && medium.acceleration < hard.acceleration &&
                   easy.cooldown > medium.cooldown && medium.cooldown > hard.cooldown && !easy.pursuing &&
                   hard.pursuing),
                  "Difficulty did not change actual movement, firing or pursuit behavior");
}

TEST_CASE("agent statistics count resident enemies and Medium is the default difficulty") {
    dotio::Application application(42);
    CHECK_MESSAGE(application.simulation().difficulty_settings().name == "MEDIUM",
                  "Default mode is not Medium");
    CHECK_MESSAGE(application.agent_counts().loaded == 0, "Unused pool slots counted as map agents");
    auto &enemies = application.simulation().get_enemies();
    enemies[0].is_active = true;
    enemies[0].frozen = false;
    enemies[1].is_active = true;
    enemies[1].frozen = true;
    CHECK_MESSAGE((application.agent_counts().loaded == 2 && application.agent_counts().active == 1),
                  "Statistics omitted frozen residents or counted them as moving agents");
    enemies[0].is_active = false;
    CHECK_MESSAGE((application.agent_counts().loaded == 1 && application.agent_counts().active == 0),
                  "Statistics retained a retired enemy");
    application.simulation().reset();
    CHECK_MESSAGE((application.agent_counts().loaded == 0 &&
                   application.simulation().difficulty_settings().name == "MEDIUM"),
                  "Death/reset spawned the whole pool or lost difficulty");
}

TEST_CASE("the neighbor index finds every simulated enemy that overlaps an area, in pool order") {
    auto world = walled_world();
    auto &enemies = world->get_enemies();
    std::mt19937 random(7);
    std::uniform_real_distribution<float> coordinate(1000, 1600), step(-30, 30), side(0, 120);
    constexpr std::size_t count = 60;
    for (std::size_t slot = 0; slot < count; ++slot)
        wake(*world, slot, {coordinate(random), coordinate(random)});
    enemies[3].frozen = true;
    enemies[4].is_active = false;
    enemies[5].body.position = {std::numeric_limits<float>::quiet_NaN(), 1200};
    dotio::Neighbors neighbors;
    for (int round = 0; round < 20; ++round) {
        CAPTURE(round);
        neighbors.index(enemies);
        for (int move = 0; move < 40; ++move) {
            const auto slot = std::size_t(random() % count);
            if (slot >= 3 && slot <= 5)
                continue;
            const float scale = random() % 10 == 0 ? 4.f : 1.f;
            enemies[slot].body.position += kinetra::Vec2{step(random), step(random)} * scale;
            neighbors.moved(enemies[slot]);
            const kinetra::Vec2 corner{coordinate(random), coordinate(random)};
            const kinetra::Aabb area{corner, corner + kinetra::Vec2{side(random), side(random)}};
            const auto found = neighbors.query(area);
            CHECK(std::is_sorted(found.begin(), found.end()));
            CHECK(std::adjacent_find(found.begin(), found.end()) == found.end());
            for (std::size_t other = 0; other < count; ++other) {
                const bool listed = std::find(found.begin(), found.end(), other) != found.end();
                if (other >= 3 && other <= 5) {
                    CHECK_FALSE(listed);
                    continue;
                }
                if (kinetra::bounds(enemies[other].body).overlaps(area))
                    CHECK_MESSAGE(listed, "Slot " << other << " overlaps the area but was not found");
            }
        }
    }
    CHECK(neighbors.query({{std::numeric_limits<float>::infinity(), 0}, {0, 0}}).empty());
    neighbors.index(enemies);
    const kinetra::Aabb around_first = kinetra::bounds(enemies[0].body);
    REQUIRE(std::find(neighbors.query(around_first).begin(), neighbors.query(around_first).end(), 0u) !=
            neighbors.query(around_first).end());
    const auto first = enemies[0].body.position;
    enemies[0].body.position.x = std::numeric_limits<float>::quiet_NaN();
    neighbors.moved(enemies[0]);
    enemies[0].body.position = first;
    const auto &after = neighbors.query(around_first);
    CHECK(std::find(after.begin(), after.end(), 0u) == after.end());
}

TEST_CASE("an enemy is pushed out of the neighbors it overlaps in pool order") {
    for (const bool swapped : {false, true}) {
        CAPTURE(swapped);
        auto world = fixture();
        auto &enemies = world->get_enemies();
        auto &enemy = enemies[0];
        std::array<kinetra::Vec2, 2> offsets{kinetra::Vec2{enemy.body.radius, 0},
                                             kinetra::Vec2{0.5f * enemy.body.radius, enemy.body.radius}};
        if (swapped)
            std::swap(offsets[0], offsets[1]);
        world->add_enemy(enemy.body.position + offsets[0], enemy.target, 8);
        world->add_enemy(enemy.body.position + offsets[1], enemy.target, 8);
        const std::array<dotio::Enemy, 2> before{enemies[1], enemies[2]};
        world->neighbors().index(enemies);
        enemy.update(1);
        REQUIRE(enemy.separation() != kinetra::Vec2{});
        const auto unpushed = enemy.body.position - enemy.separation();
        const auto push = [&](std::array<std::size_t, 2> order) {
            auto body = enemy.body;
            body.position = unpushed;
            for (const auto index : order) {
                auto neighbor = before[index].body;
                if (const auto contact = kinetra::collide(body, neighbor))
                    kinetra::resolve_contact(body, neighbor, *contact);
            }
            return body.position;
        };
        const auto pool_order = push({0, 1}), reverse = push({1, 0});
        REQUIRE(kinetra::length(pool_order - reverse) > 0.5f);
        CHECK(enemy.body.position.x == doctest::Approx(pool_order.x).epsilon(1e-5));
        CHECK(enemy.body.position.y == doctest::Approx(pool_order.y).epsilon(1e-5));
    }
}

TEST_CASE("each neighbor an enemy pushes meets it at the velocity of its own move") {
    auto world = fixture();
    auto &enemies = world->get_enemies();
    auto &enemy = enemies[0];
    const float radius = enemy.body.radius;
    world->add_enemy(enemy.body.position + kinetra::Vec2{radius, 0}, enemy.target, 8);
    world->add_enemy(enemy.body.position + kinetra::Vec2{0.5f * radius, radius}, enemy.target, 8);
    enemies[1].body.velocity = {-3, 0};
    enemies[2].body.velocity = {0, -3};
    const std::array<dotio::Enemy, 2> before{enemies[1], enemies[2]};
    const auto start = enemy.body.position;
    world->neighbors().index(enemies);
    enemy.update(1);
    REQUIRE(enemy.separation() != kinetra::Vec2{});
    CHECK(enemy.body.velocity == enemy.body.position - start);
    const auto unpushed = enemy.body.position - enemy.separation();
    const auto moving = unpushed - start;
    const auto replay = [&](bool velocity_per_neighbor) {
        auto body = enemy.body;
        body.position = unpushed;
        body.velocity = moving;
        std::array<kinetra::Vec2, 2> velocities{};
        for (std::size_t index = 0; index < velocities.size(); ++index) {
            auto neighbor = before[index].body;
            if (const auto contact = kinetra::collide(body, neighbor)) {
                kinetra::resolve_contact(body, neighbor, *contact);
                if (velocity_per_neighbor)
                    body.velocity = moving;
            }
            velocities[index] = neighbor.velocity;
        }
        return velocities;
    };
    const auto met = replay(true), accumulated = replay(false);
    REQUIRE(kinetra::length(met[1] - accumulated[1]) > 0.1f);
    for (std::size_t index = 0; index < met.size(); ++index) {
        CAPTURE(index);
        CHECK(enemies[index + 1].body.velocity.x == doctest::Approx(met[index].x).epsilon(1e-4));
        CHECK(enemies[index + 1].body.velocity.y == doctest::Approx(met[index].y).epsilon(1e-4));
    }
}

TEST_CASE("enemies freeze outside the activity window and release their state when evicted") {
    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    const auto before = enemy.body.position;
    world->stream_enemies({550, 550}, {50, 50}, {100, 100}, {1000, 1000});
    CHECK_MESSAGE((enemy.is_active && enemy.frozen), "Enemy beyond normal view did not freeze");
    const auto cooldown = enemy.weapon().cooldown();
    enemy.tick();
    enemy_update(*world);
    CHECK_MESSAGE((enemy.body.position == before && enemy.weapon().cooldown() == cooldown),
                  "Frozen enemy advanced motion or AI timer");
    world->stream_enemies({10000, 10000}, {50, 50}, {100, 100}, {1000, 1000});
    CHECK_MESSAGE((!enemy.is_active && !enemy.route.following()),
                  "Distant enemy retained active state or route");
    dotio::Application application(42);
    kinetra::Camera2D camera;
    dotio::Commands commands;
    commands.zoom_steps = -100;
    application.advance(0, commands, camera);
    CHECK_MESSAGE(camera.pixels_per_unit == 25, "Normal Dotio zoom escaped limit");
    const auto player_center = application.simulation().get_player().body.position;
    auto &population = application.simulation().get_enemies();
    for (std::size_t i = 0; i < 3; ++i) {
        population[i].is_active = true;
        population[i].frozen = true;
        population[i].body.position =
            player_center +
            kinetra::Vec2{i == 0 ? 2000.f : camera.viewport.x * 4.5f + (i == 1 ? -1.f : 1.f), 0};
    }
    application.advance(1.0 / 60, {}, camera);
    CHECK_MESSAGE((!population[0].frozen && !population[1].frozen && population[2].frozen),
                  "Agents did not stay active until 90 percent of maximum debug view in normal mode");
    population[2].route.follow({cell_center(80, 80)});
    application.debug = true;
    application.ghost = true;
    application.simulation().get_ghost().body.position =
        application.simulation().get_player().body.position + kinetra::Vec2{5000, 5000};
    application.advance(1.0 / 60, commands, camera);
    for (const auto &agent : application.simulation().get_enemies())
        if (agent.is_active) {
            const auto delta = agent.body.position - application.simulation().get_player().body.position;
            CHECK_MESSAGE(agent.frozen == (std::abs(delta.x) > camera.viewport.x * 4.5f ||
                                           std::abs(delta.y) > camera.viewport.y * 4.5f),
                          "Ghost changed the player-centered activity window");
            if (agent.frozen)
                CHECK_MESSAGE(!agent.route.following(), "Frozen agent retained a path");
        }
    CHECK_MESSAGE(camera.pixels_per_unit == 2.5f, "Debug Dotio zoom failed to extend view");
}

TEST_CASE("legacy and world coordinates convert both ways") {
    CHECK(dotio::to_world({250, -125}) == kinetra::Vec2{10, 5});
    CHECK(dotio::from_world({10, 5}) == kinetra::Vec2{250, -125});
    CHECK(dotio::from_world(dotio::to_world({250, -125})) == kinetra::Vec2{250, -125});
}

TEST_CASE("a world starts with the preset of its difficulty and the default enemy tuning") {
    for (auto difficulty : {dotio::Difficulty::easy, dotio::Difficulty::medium, dotio::Difficulty::hard}) {
        const auto constructed = std::make_unique<dotio::Simulation>(difficulty);
        CHECK_MESSAGE(constructed->settings() == dotio::settings_for(difficulty),
                      "A constructed world does not start with its preset");
        auto world = std::make_unique<dotio::Simulation>();
        world->initialize(42, difficulty);
        CHECK_MESSAGE(world->settings() == dotio::settings_for(difficulty),
                      "An initialized world does not start with its preset");
        CHECK_MESSAGE(&world->difficulty_settings() == &world->settings(),
                      "Readers of the difficulty settings do not see the tunable copy");
        CHECK_MESSAGE(world->enemy_tuning() == dotio::EnemyTuning{},
                      "Enemy tuning does not start at default");
    }
    const dotio::EnemyTuning defaults;
    CHECK_MESSAGE((defaults.wander == dotio::WanderMode::steering && defaults.wander_force == 0.75f &&
                   defaults.attack_force == 0.85f && defaults.pursue_force == 0.85f &&
                   defaults.recover_force == 1.1f && defaults.kamikaze_force == 1.3f &&
                   defaults.hunt_force == 0.5f),
                  "Default enemy tuning lost steering wander or a force of the original game");
}

TEST_CASE("tuned balance survives the player's death and reset_tuning restores preset and defaults") {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42, dotio::Difficulty::hard);
    open_map(world->grid());
    const auto preset = dotio::settings_for(dotio::Difficulty::hard);
    world->settings().movement_multiplier = 2;
    world->settings().enemy_hits = 5;
    world->settings().active_spawn_limit = 3;
    world->enemy_tuning().wander = dotio::WanderMode::path;
    world->enemy_tuning().pursue_force = 2;
    const auto tuned_settings = world->settings();
    const auto tuned_enemies = world->enemy_tuning();
    world->reset();
    CHECK_MESSAGE((world->settings() == tuned_settings && world->enemy_tuning() == tuned_enemies),
                  "The player's death discarded tuned values");
    auto &enemy = world->get_enemies()[0];
    enemy.reset();
    CHECK_MESSAGE(enemy.hits_remaining == 5, "A respawned enemy ignores the tuned hit points");
    world->reset_tuning();
    CHECK_MESSAGE(world->settings() == preset, "reset_tuning did not restore the preset of the difficulty");
    CHECK_MESSAGE(world->enemy_tuning() == dotio::EnemyTuning{},
                  "reset_tuning did not restore the default enemy tuning");
    CHECK_MESSAGE(world->difficulty_settings().name == "HARD", "reset_tuning changed the difficulty");
    world->settings().movement_multiplier = 2;
    world->enemy_tuning().wander_force = 2;
    world->initialize(42, dotio::Difficulty::easy);
    CHECK_MESSAGE((world->settings() == dotio::settings_for(dotio::Difficulty::easy) &&
                   world->enemy_tuning() == dotio::EnemyTuning{}),
                  "A new world kept tuning of the previous one");
}

TEST_CASE("a changed movement multiplier changes how far wandering and pursuing enemies get") {
    for (const bool pursuing : {false, true}) {
        CAPTURE(pursuing);
        const float preset = dotio::settings_for(dotio::Difficulty::easy).movement_multiplier;
        const float normal = travelled(preset, pursuing), doubled = travelled(2 * preset, pursuing);
        CHECK_MESSAGE(normal > dotio::Grid::cell_size, "The enemy hardly moved at its preset");
        CHECK_MESSAGE(std::abs(doubled - 2 * normal) < 0.01f * normal,
                      "Twice the movement multiplier did not carry the enemy twice as far");
        CHECK_MESSAGE(travelled(0, pursuing) == 0, "An enemy moved without a movement multiplier");
    }
}

TEST_CASE("validation accepts the presets and rejects balance a world cannot run with") {
    using Settings = dotio::DifficultySettings;
    using Tuning = dotio::EnemyTuning;
    for (const auto &preset : dotio::difficulty_presets)
        CHECK_NOTHROW_MESSAGE(dotio::validate(preset), preset.name);
    CHECK_NOTHROW(dotio::validate(Tuning{}));
    const std::vector<std::pair<const char *, void (*)(Settings &)>> accepted_settings{
        {"no spawns", [](Settings &s) { s.active_spawn_limit = 0; }},
        {"no spawn rate", [](Settings &s) { s.spawn_rate_multiplier = 0; }},
        {"standing enemies", [](Settings &s) { s.movement_multiplier = 0; }},
        {"fastest enemies", [](Settings &s) { s.movement_multiplier = dotio::max_movement_multiplier; }},
        {"a shot per decision", [](Settings &s) { s.fire_interval_multiplier = 0; }},
        {"no prediction", [](Settings &s) { s.prediction = 0; }},
        {"one pursuit cycle and one hit", [](Settings &s) { s.pursuit_cycles = s.enemy_hits = 1; }},
        {"no gifts from kills", [](Settings &s) { s.kill_gift_chance = 0; }},
        {"a gift from each kill", [](Settings &s) { s.kill_gift_chance = 1; }},
        {"no elites", [](Settings &s) { s.first_elite_share = s.later_elite_share = 0; }},
        {"a hunter from the start, and the next at once",
         [](Settings &s) { s.first_hunter_seconds = s.later_hunter_seconds = 0; }},
        {"only elites", [](Settings &s) { s.first_elite_share = s.later_elite_share = 1; }},
    };
    for (const auto &[what, change] : accepted_settings) {
        auto settings = dotio::settings_for(dotio::Difficulty::medium);
        change(settings);
        CHECK_NOTHROW_MESSAGE(dotio::validate(settings), what);
    }
    const std::vector<std::pair<const char *, void (*)(Settings &)>> rejected_settings{
        {"negative spawn limit", [](Settings &s) { s.active_spawn_limit = -1; }},
        {"negative spawn rate", [](Settings &s) { s.spawn_rate_multiplier = -0.5f; }},
        {"nonfinite spawn rate", [](Settings &s) { s.spawn_rate_multiplier = std::nanf(""); }},
        {"negative crowd load", [](Settings &s) { s.crowd_load_multiplier = -1; }},
        {"nonfinite crowd load", [](Settings &s) { s.crowd_load_multiplier = std::nanf(""); }},
        {"negative spawn spacing", [](Settings &s) { s.spawn_spacing = -1; }},
        {"nonfinite spawn spacing", [](Settings &s) { s.spawn_spacing = std::nanf(""); }},
        {"negative movement", [](Settings &s) { s.movement_multiplier = -1; }},
        {"nonfinite movement", [](Settings &s) { s.movement_multiplier = std::nanf(""); }},
        {"movement past walls",
         [](Settings &s) { s.movement_multiplier = std::nextafter(dotio::max_movement_multiplier, 100.f); }},
        {"negative fire interval", [](Settings &s) { s.fire_interval_multiplier = -1; }},
        {"nonfinite fire interval",
         [](Settings &s) { s.fire_interval_multiplier = std::numeric_limits<float>::infinity(); }},
        {"projectile without speed", [](Settings &s) { s.projectile_speed = 0; }},
        {"negative projectile speed", [](Settings &s) { s.projectile_speed = -13; }},
        {"nonfinite projectile speed",
         [](Settings &s) { s.projectile_speed = std::numeric_limits<float>::infinity(); }},
        {"negative prediction", [](Settings &s) { s.prediction = -0.1f; }},
        {"nonfinite prediction", [](Settings &s) { s.prediction = std::nanf(""); }},
        {"no pursuit cycle", [](Settings &s) { s.pursuit_cycles = 0; }},
        {"no hit point", [](Settings &s) { s.enemy_hits = 0; }},
        {"negative gift chance", [](Settings &s) { s.kill_gift_chance = -0.1f; }},
        {"gift chance past one", [](Settings &s) { s.kill_gift_chance = 1.1f; }},
        {"nonfinite gift chance", [](Settings &s) { s.kill_gift_chance = std::nanf(""); }},
        {"negative first elite share", [](Settings &s) { s.first_elite_share = -0.1f; }},
        {"first elite share past one", [](Settings &s) { s.first_elite_share = 1.1f; }},
        {"nonfinite first elite share", [](Settings &s) { s.first_elite_share = std::nanf(""); }},
        {"negative later elite share", [](Settings &s) { s.later_elite_share = -0.1f; }},
        {"later elite share past one", [](Settings &s) { s.later_elite_share = 1.1f; }},
        {"negative first hunter time", [](Settings &s) { s.first_hunter_seconds = -1; }},
        {"nonfinite first hunter time", [](Settings &s) { s.first_hunter_seconds = std::nanf(""); }},
        {"negative later hunter time", [](Settings &s) { s.later_hunter_seconds = -1; }},
        {"nonfinite later hunter time", [](Settings &s) { s.later_hunter_seconds = std::nanf(""); }},
        {"nonfinite later elite share", [](Settings &s) { s.later_elite_share = std::nanf(""); }},
    };
    for (const auto &[what, change] : rejected_settings) {
        auto settings = dotio::settings_for(dotio::Difficulty::medium);
        change(settings);
        CHECK_THROWS_AS_MESSAGE(dotio::validate(settings), std::invalid_argument, what);
    }
    for (const auto force : {&Tuning::wander_force, &Tuning::attack_force, &Tuning::pursue_force,
                             &Tuning::recover_force, &Tuning::kamikaze_force, &Tuning::hunt_force}) {
        for (const float accepted : {0.f, dotio::max_state_force}) {
            Tuning tuning;
            tuning.*force = accepted;
            CHECK_NOTHROW_MESSAGE(dotio::validate(tuning), accepted);
        }
        for (const float rejected : {-0.1f, std::nextafter(dotio::max_state_force, 100.f), std::nanf(""),
                                     std::numeric_limits<float>::infinity()}) {
            Tuning tuning;
            tuning.*force = rejected;
            CHECK_THROWS_AS_MESSAGE(dotio::validate(tuning), std::invalid_argument, rejected);
        }
    }
    Tuning unknown_mode;
    unknown_mode.wander = static_cast<dotio::WanderMode>(2);
    CHECK_THROWS_AS(dotio::validate(unknown_mode), std::invalid_argument);
}

TEST_CASE("the largest accepted speed does not carry an enemy through a wall") {
    auto world = walled_world();
    carve(world->grid(), 10, 10, 10, 20);
    carve(world->grid(), 10, 22, 10, 30);
    world->settings().movement_multiplier = dotio::max_movement_multiplier;
    world->enemy_tuning().attack_force = dotio::max_state_force;
    REQUIRE_NOTHROW(dotio::validate(world->settings()));
    REQUIRE_NOTHROW(dotio::validate(world->enemy_tuning()));
    world->get_player().body.position = cell_center(10, 29);
    auto &enemy = wanderer(*world, cell_center(10, 11), 0);
    enemy.fear = 0;
    enter(enemy, AiState::attack);
    const float wall = 21 * dotio::Grid::cell_size;
    float fastest = 0, deepest = 0;
    for (int start = 0; start < 50; start += 5) {
        enemy.body.position = cell_center(10, 11) + kinetra::Vec2{float(start), 0};
        enemy.body.velocity = {};
        for (int update = 0; update < 120; ++update) {
            const auto before = enemy.body.position;
            enemy_update(*world);
            fastest = std::max(fastest, kinetra::length(enemy.body.position - before));
            deepest = std::max(deepest, enemy.body.position.x + enemy.body.radius - wall);
        }
    }
    CHECK_MESSAGE(fastest > 0.4f * dotio::Grid::cell_size, "The enemy did not reach the speed under test");
    CHECK_MESSAGE(deepest < 1, "An enemy at the largest accepted speed got into a wall");
}

TEST_CASE("every state accelerates an enemy with its force from the enemy tuning") {
    auto world = fixture();
    auto &enemy = world->get_enemies()[0];
    auto &tuning = world->enemy_tuning();
    const float multiplier = world->difficulty_settings().movement_multiplier;
    struct StateForce {
        AiState state;
        float dotio::EnemyTuning::*force;
        float original;
    };
    const std::array<StateForce, 5> states{{{AiState::wander, &dotio::EnemyTuning::wander_force, 0.75f},
                                            {AiState::attack, &dotio::EnemyTuning::attack_force, 0.85f},
                                            {AiState::pursue, &dotio::EnemyTuning::pursue_force, 0.85f},
                                            {AiState::recover, &dotio::EnemyTuning::recover_force, 1.1f},
                                            {AiState::kamikaze, &dotio::EnemyTuning::kamikaze_force, 1.3f}}};
    const auto near = [](float actual, float expected) { return std::abs(actual - expected) < 0.0001f; };
    for (const auto mode : {dotio::WanderMode::steering, dotio::WanderMode::path}) {
        for (const auto &tuned : states) {
            CAPTURE(name(tuned.state));
            tuning = {};
            tuning.wander = mode;
            CHECK_MESSAGE(near(acceleration(enemy, tuned.state), tuned.original * multiplier),
                          "The default force does not reproduce the original acceleration");
            tuning.*tuned.force = 2;
            for (const auto &measured : states)
                CHECK_MESSAGE(near(acceleration(enemy, measured.state),
                                   (&measured == &tuned ? 2 : measured.original) * multiplier),
                              "A tuned force did not change exactly the acceleration of its own state");
        }
    }
}

TEST_CASE("a steering wanderer moves down a corridor without a path and stays off its walls") {
    auto world = walled_world();
    carve(world->grid(), 10, 10, 10, 40);
    auto &enemy = wanderer(*world, cell_center(10, 12), 0);
    const float middle = cell_center(10, 12).y;
    float off_middle = 0;
    bool path_free = true;
    for (int update = 0; update < 300; ++update) {
        run(*world, 1, update);
        path_free = path_free && !enemy.route.following();
        off_middle = std::max(off_middle, std::abs(enemy.body.position.y - middle));
    }
    CHECK_MESSAGE(state_of(enemy) == AiState::wander,
                  "The enemy left its wander state without seeing the player");
    CHECK_MESSAGE(path_free, "Steering wander planned a path");
    CHECK_MESSAGE(enemy.body.position.x > cell_center(10, 18).x,
                  "The wanderer did not advance down the corridor");
    CHECK_MESSAGE(off_middle + enemy.body.radius < dotio::Grid::cell_size / 2,
                  "The wanderer's body touched a corridor wall");
}

TEST_CASE("a steering wanderer turns away from a wall ahead before touching it and keeps moving") {
    auto world = walled_world();
    carve(world->grid(), 10, 10, 30, 30);
    const float wall = 10 * dotio::Grid::cell_size;
    auto &enemy = wanderer(*world, cell_center(20, 12), std::numbers::pi_v<float>);
    float nearest = enemy.body.position.x, slowest_second = std::numeric_limits<float>::infinity();
    float retreat = 0;
    for (int second = 0; second < 5; ++second) {
        float walked = 0;
        for (int update = second * 60; update < second * 60 + 60; ++update) {
            const auto before = enemy.body.position;
            run(*world, 1, update);
            walked += kinetra::length(enemy.body.position - before);
            if (enemy.body.position.x < nearest) {
                nearest = enemy.body.position.x;
                retreat = 0;
            }
            retreat = std::max(retreat, enemy.body.position.x - nearest);
        }
        slowest_second = std::min(slowest_second, walked);
    }
    CHECK_MESSAGE(nearest < cell_center(20, 11).x, "The wanderer never approached the wall");
    CHECK_MESSAGE(nearest - enemy.body.radius > wall,
                  "The wanderer's body reached the wall it was heading for");
    CHECK_MESSAGE(slowest_second > 0.5f * 60 * wander_speed(*world), "The wanderer stalled at the wall");
    CHECK_MESSAGE(retreat > dotio::Grid::cell_size, "The wanderer stayed at the wall");
}

TEST_CASE("a steering wanderer turns around in a dead end and leaves it") {
    auto world = walled_world();
    carve(world->grid(), 10, 10, 10, 20);
    auto &enemy = wanderer(*world, cell_center(10, 18), 0);
    float deepest = enemy.body.position.x;
    int updates = 0;
    for (; updates < 600 && enemy.body.position.x > cell_center(10, 14).x; ++updates) {
        run(*world, 1, updates);
        deepest = std::max(deepest, enemy.body.position.x);
    }
    CHECK_MESSAGE(deepest > cell_center(10, 19).x, "The wanderer never walked into the dead end");
    CHECK_MESSAGE(deepest + enemy.body.radius < 21 * dotio::Grid::cell_size,
                  "The wanderer ran into the end wall");
    CHECK_MESSAGE(updates < 600, "The wanderer did not leave the dead end within ten seconds");
    CHECK_MESSAGE(!enemy.route.following(), "Leaving a dead end planned a path");
}

TEST_CASE("a steering wanderer heading into a corner keeps walking and gets out of it") {
    const float pi = std::numbers::pi_v<float>;
    for (const float heading : {0.f, -pi / 8, -pi / 4, -3 * pi / 8, -pi / 2}) {
        CAPTURE(heading);
        auto world = walled_world();
        carve(world->grid(), 10, 10, 30, 30);
        const kinetra::Vec2 corner{31 * dotio::Grid::cell_size, 10 * dotio::Grid::cell_size};
        auto &enemy = wanderer(*world, cell_center(11, 29), heading);
        float slowest_half_second = std::numeric_limits<float>::infinity();
        float closest = std::numeric_limits<float>::infinity();
        float retreat = 0;
        int sharp_turns = 0;
        for (int window = 0; window < 6; ++window) {
            float walked = 0;
            for (int update = window * 30; update < window * 30 + 30; ++update) {
                const auto before = enemy.body.position;
                const float facing = enemy.wander_heading;
                run(*world, 1, update);
                walked += kinetra::length(enemy.body.position - before);
                const float distance = kinetra::length(enemy.body.position - corner);
                if (distance < closest) {
                    closest = distance;
                    retreat = 0;
                }
                retreat = std::max(retreat, distance - closest);
                sharp_turns += std::abs(std::remainder(enemy.wander_heading - facing, 2 * pi)) > 0.75f;
            }
            if (window > 0)
                slowest_half_second = std::min(slowest_half_second, walked);
        }
        CHECK_MESSAGE(slowest_half_second > 0.5f * 30 * wander_speed(*world),
                      "The wanderer stalled in the corner");
        CHECK_MESSAGE(sharp_turns <= 4, "The wanderer kept turning back and forth in the corner");
        CHECK_MESSAGE(retreat > dotio::Grid::cell_size, "The wanderer did not get out of the corner");
    }
}

TEST_CASE("the wander feelers follow the heading and steering reacts to exactly those segments") {
    auto world = walled_world();
    carve(world->grid(), 10, 10, 30, 30);
    const float cell = dotio::Grid::cell_size;
    auto &enemy = wanderer(*world, cell_center(20, 20), 0.5f);
    const auto feelers = dotio::wander_feelers(enemy);
    const std::array<float, 3> lengths{dotio::wander_forward_feeler_cells * cell,
                                       dotio::wander_side_feeler_cells * cell,
                                       dotio::wander_side_feeler_cells * cell};
    const std::array<float, 3> angles{0.5f, 0.5f + dotio::wander_side_feeler_angle_rad,
                                      0.5f - dotio::wander_side_feeler_angle_rad};
    for (std::size_t i = 0; i < feelers.size(); ++i) {
        const auto reach = feelers[i].end - feelers[i].start;
        CHECK_MESSAGE(feelers[i].start == enemy.body.position, "A feeler does not start at the enemy");
        CHECK_MESSAGE(std::abs(kinetra::length(reach) - lengths[i]) < 0.001f,
                      "A feeler has the wrong length");
        CHECK_MESSAGE(std::abs(kinetra::atan2(reach.y, reach.x) - angles[i]) < 0.0001f,
                      "A feeler has the wrong angle");
    }
    CHECK_MESSAGE((dotio::wander_forward_feeler == 0 && dotio::wander_positive_feeler == 1 &&
                   dotio::wander_negative_feeler == 2),
                  "The feeler order changed");
    const auto blocked = [&world](const kinetra::Segment &feeler) {
        kinetra::Vec2 hit{};
        return world->grid().is_intersecting_any_cell(feeler, hit);
    };
    const auto blocked_feelers = [&](const dotio::Enemy &subject) {
        const auto tested = dotio::wander_feelers(subject);
        return std::array<bool, 3>{blocked(tested[0]), blocked(tested[1]), blocked(tested[2])};
    };
    CHECK_MESSAGE((blocked_feelers(enemy) == std::array{false, false, false}),
                  "A feeler is blocked in the open");
    move_by_state(enemy);
    CHECK_MESSAGE(enemy.wander_heading == 0.5f,
                  "Steering changed the heading although no feeler was blocked");
    const float east_wall = 31 * cell;
    enemy.body.position = {east_wall - 30, cell_center(20, 30).y};
    enemy.wander_heading = std::numbers::pi_v<float> / 2;
    enemy.wander_side = -1;
    CHECK_MESSAGE((blocked_feelers(enemy) == std::array{false, false, true}),
                  "Only the side feeler toward the wall should be blocked");
    move_by_state(enemy);
    CHECK_MESSAGE(std::abs(enemy.wander_heading - (std::numbers::pi_v<float> / 2 +
                                                   dotio::wander_side_turn_rad_per_update)) < 0.0001f,
                  "A blocked side feeler did not nudge the heading away from its side");
    CHECK_MESSAGE(enemy.wander_side == 1, "The side away from the wall did not become the preferred one");
    enemy.body.position = {east_wall - 50, cell_center(20, 30).y};
    enemy.body.velocity = {};
    enemy.wander_heading = 0;
    CHECK_MESSAGE(blocked_feelers(enemy)[dotio::wander_forward_feeler], "The forward feeler misses the wall");
    move_by_state(enemy);
    CHECK_MESSAGE(!blocked_feelers(enemy)[dotio::wander_forward_feeler],
                  "Steering left the heading on a blocked forward feeler");
    CHECK_MESSAGE(std::abs(enemy.wander_heading - dotio::wander_fan_rad[1]) < 0.0001f,
                  "The heading did not turn to the first free direction on the preferred side");
    CHECK_MESSAGE(enemy.wander_side == 1, "A turn to the preferred side changed the preference");
    CHECK_MESSAGE(enemy.body.velocity.x < 0, "The enemy still accelerates toward the wall");
    enemy.body.position = cell_center(10, 30);
    enemy.wander_heading = 0;
    enemy.wander_side = -1;
    move_by_state(enemy);
    CHECK_MESSAGE(std::abs(enemy.wander_heading - dotio::wander_fan_rad[1]) < 0.0001f,
                  "The heading did not turn to the free side");
    CHECK_MESSAGE(enemy.wander_side == 1, "The side that was free did not become the preferred one");
}

TEST_CASE("steering wander repeats for a world seed and differs between seeds") {
    struct Pose {
        float heading, x, y;
        bool operator==(const Pose &) const = default;
    };
    const auto wander = [](std::uint32_t seed) {
        auto world = walled_world(seed);
        carve(world->grid(), 10, 10, 20, 20);
        std::vector<std::pair<float, float>> initial;
        for (const auto &enemy : world->get_enemies())
            initial.emplace_back(enemy.wander_heading, enemy.wander_side);
        auto &enemy = wanderer(*world, cell_center(15, 15), world->get_enemies()[7].wander_heading, 7);
        std::vector<Pose> poses;
        for (int update = 0; update < 600; ++update) {
            run(*world, 1, update);
            poses.push_back({enemy.wander_heading, enemy.body.position.x, enemy.body.position.y});
        }
        return std::pair{initial, poses};
    };
    const auto first = wander(42), again = wander(42), other = wander(43);
    CHECK_MESSAGE(first.first == again.first, "Enemies of one seed start with different headings or sides");
    CHECK_MESSAGE(first.second == again.second, "Steering wander is not repeatable for a world seed");
    CHECK_MESSAGE(first.first != other.first, "Another seed gave the same starting headings");
    CHECK_MESSAGE(first.second != other.second, "Another seed gave the same wander");
}

TEST_CASE("path mode still plans wander paths and steering drops them again") {
    auto world = walled_world();
    carve(world->grid(), 10, 10, 20, 20);
    world->enemy_tuning().wander = dotio::WanderMode::path;
    auto &enemy = wanderer(*world, cell_center(15, 15), 0);
    int updates = 0;
    for (; updates < 60 && !enemy.route.following(); ++updates)
        run(*world, 1, updates);
    REQUIRE_MESSAGE(enemy.route.following(), "Path mode planned no wander path");
    for (const auto waypoint : enemy.route.route())
        CHECK_MESSAGE(world->grid().cell(int(waypoint.y / 100), int(waypoint.x / 100)) == 0,
                      "A wander path enters a wall");
    const float heading = enemy.wander_heading;
    run(*world, 30, updates);
    CHECK_MESSAGE(enemy.wander_heading == heading, "Path mode changed the steering heading");
    CHECK_MESSAGE(state_of(enemy) == AiState::wander,
                  "The enemy left its wander state without seeing the player");
    world->enemy_tuning().wander = dotio::WanderMode::steering;
    enemy.route.follow({cell_center(15, 15)});
    enemy_update(*world);
    CHECK_MESSAGE(!enemy.route.following(), "Steering wander kept a path from path mode");
}
TEST_CASE("the inspector selection expires when a live enemy is replaced in its slot") {
    dotio::Application application(42);
    auto &enemies = application.simulation().get_enemies();
    auto &first = enemies[0];
    auto &second = enemies[1];
    first.reset();
    first.body.position = {100, 200};
    second.reset();
    second.body.position = {200, 200};
    application.select_enemy(dotio::to_world(first.body.position));
    REQUIRE(application.selected_enemy() == &first);
    const auto wandering = application.inspect_enemy();
    REQUIRE(wandering);
    CHECK(wandering->groups.front().rows.front().value == "WANDER");
    enter(first, AiState::attack);
    const auto attacking = application.inspect_enemy();
    REQUIRE(attacking);
    CHECK(attacking->title == wandering->title);
    CHECK(attacking->groups.front().rows.front().value == "ATTACK");
    application.select_enemy(dotio::to_world(second.body.position));
    REQUIRE(application.selected_enemy() == &second);
    second.is_active = false;
    CHECK_FALSE(application.inspect_enemy());
    second.reset();
    CHECK_FALSE(application.inspect_enemy());
    application.select_enemy(dotio::to_world(second.body.position));
    CHECK(application.selected_enemy() == &second);
    application.clear_selected_enemy();
    CHECK_FALSE(application.inspect_enemy());
}

TEST_CASE("fixed-cadence Dotio snapshots for the inspector trace") {
    dotio::Application application(42);
    kinetra::Camera2D camera;
    camera.pixels_per_unit = dotio::initial_zoom;
    bool spawned = false;
    for (std::uint64_t tick = 1; tick <= 300; ++tick) {
        application.advance(dotio::Application::tick_seconds, {}, camera);
        const auto snapshot = application.inspect_enemy(0, 1);
        if (tick == 1)
            CHECK_FALSE(snapshot);
        if (snapshot) {
            spawned = true;
            CHECK(snapshot->title == "ENEMY 0-1");
        }
        CHECK_FALSE(application.inspect_enemy(0, 2));
        std::cout << "TRACE_RECORD ";
        kinetra_lab::write_inspector_tick(std::cout, tick, "ENEMY 0-1", snapshot ? &*snapshot : nullptr);
    }
    CHECK(spawned);
}

namespace {
std::unique_ptr<dotio::Application> started(kinetra::Camera2D &camera, int updates = 240) {
    auto application = std::make_unique<dotio::Application>(42);
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    application->debug = true;
    for (int update = 0; update < updates; ++update)
        application->advance(dotio::Application::tick_seconds, {}, camera);
    return application;
}
std::size_t select_first(dotio::Application &application) {
    auto &enemies = application.simulation().get_enemies();
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot)
        if (enemies[slot].is_active && !enemies[slot].frozen) {
            application.select_enemy(dotio::to_world(enemies[slot].body.position));
            REQUIRE(application.selected_enemy() == &enemies[slot]);
            return slot;
        }
    FAIL("No awake enemy to select");
    return 0;
}
}

TEST_CASE("the systems section lists every system that may be switched off in tick order, all on") {
    static_assert(dotio::game_systems.size() == dotio::GameTick::size);
    for (std::size_t index = 0; index < dotio::game_systems.size(); ++index)
        CHECK(dotio::game_systems[index].index == index);
    dotio::Application application(42);
    menu_row(application, "SYSTEMS").action();
    const auto rows = application.debug_entries();
    const std::vector<std::string> expected{"MOVE PLAYER", "STREAM WINDOW", "CONSTRAIN PLAYER", "SHOOT BOLT",
                                            "DECIDE",      "MOVE ENEMIES",  "MOVE CRATES",      "MOVE BOLTS",
                                            "MOVE ARROWS", "CLAMP PLAYER"};
    const auto heading =
        std::find_if(rows.begin(), rows.end(), [](const auto &row) { return row.label == "SYSTEMS"; });
    REQUIRE(heading != rows.end());
    REQUIRE(rows.end() - heading > std::ptrdiff_t(expected.size()));
    for (std::size_t index = 0; index < expected.size(); ++index) {
        const auto &row = heading[std::ptrdiff_t(index) + 1];
        CAPTURE(index);
        CHECK(row.label == expected[index]);
        CHECK((row.kind == kinetra::DebugEntryKind::check && row.depth == 1 && row.active()));
    }
    CHECK(heading[std::ptrdiff_t(expected.size()) + 1].label == "RESET PARAMETERS");
    CHECK(application.game_tick().all_enabled());
    CHECK(application.systems_off().empty());
}

TEST_CASE("a systems row switches its system off and on, and the trace says so while it is off") {
    kinetra::Camera2D camera;
    auto application = started(camera);
    const auto &enemy = application->simulation().get_enemies()[select_first(*application)];
    const auto trace = [&application] {
        std::ostringstream record;
        kinetra_lab::write_inspector_tick(record, 1, "ENEMY 0-1", nullptr, application->systems_off());
        return record.str();
    };
    CHECK(trace().find("systems off") == std::string::npos);

    menu_row(*application, "SYSTEMS").action();
    menu_row(*application, "MOVE ENEMIES").action();
    CHECK_FALSE(menu_row(*application, "MOVE ENEMIES").active());
    CHECK(application->systems_off() == std::vector<std::string_view>{"MOVE ENEMIES"});
    CHECK(trace().find(R"("systems off":["MOVE ENEMIES"])") != std::string::npos);
    const auto still = enemy.body.position;
    for (int update = 0; update < 30; ++update)
        application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK_MESSAGE(enemy.body.position == still, "an enemy moved with MOVE ENEMIES off");

    menu_row(*application, "MOVE ENEMIES").action();
    CHECK(application->game_tick().all_enabled());
    CHECK(trace().find("systems off") == std::string::npos);
    for (int update = 0; update < 30; ++update)
        application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK_MESSAGE(enemy.body.position != still, "MOVE ENEMIES did not run again once on");
}

TEST_CASE("RESET PARAMETERS switches every system back on") {
    dotio::Application application(42);
    menu_row(application, "SYSTEMS").action();
    menu_row(application, "DECIDE").action();
    menu_row(application, "MOVE ENEMIES").action();
    application.game_tick().disable(5);
    REQUIRE(application.systems_off() ==
            std::vector<std::string_view>{"DECIDE", "PASS ENEMIES", "MOVE ENEMIES"});
    menu_row(application, "RESET PARAMETERS").action();
    CHECK(application.game_tick().all_enabled());
    CHECK(application.systems_off().empty());
    CHECK(menu_row(application, "DECIDE").active());
}

TEST_CASE("a round on the old routes does not count, and a reset or restart smooths them again (#247)") {
    constexpr dotio::PathSettings smoothed{.smoothing = kinetra::PathSmoothing::fillet, .pursuit = true};
    dotio::Application application(42, dotio::Difficulty::hard);
    auto &world = application.simulation();
    CHECK(world.enemy_tuning().paths == smoothed);
    CHECK(world.round_counts());
    world.enemy_tuning().paths = dotio::cell_by_cell_paths;
    CHECK_FALSE_MESSAGE(world.round_counts(), "A round on the old routes counts for the records");
    world.reset();
    CHECK_MESSAGE(world.enemy_tuning().paths == dotio::cell_by_cell_paths,
                  "The player's death discarded the chosen routes");
    menu_row(application, "RESET PARAMETERS").action();
    CHECK(world.enemy_tuning().paths == smoothed);
    world.enemy_tuning().paths = dotio::cell_by_cell_paths;
    application.restart(7, dotio::Balance(dotio::Difficulty::easy));
    CHECK(application.simulation().enemy_tuning().paths == smoothed);
    CHECK(application.simulation().round_counts());
}

TEST_CASE("a seeded game runs with each system off alone, and a system switched off and on changes nothing" *
          doctest::test_suite("long")) {
    for (const auto &system : dotio::game_systems) {
        if (!system.row)
            continue;
        CAPTURE(system.label);
        CHECK_NOTHROW(scripted_run(
            42, 10, nullptr, dotio::Difficulty::hard, [&system](dotio::Application &application) {
                application.game_tick().disable(system.index);
                REQUIRE(application.systems_off() == std::vector<std::string_view>{system.label});
            }));
    }
    CHECK(scripted_run(42, 30, nullptr, dotio::Difficulty::medium, [](dotio::Application &application) {
              menu_row(application, "SYSTEMS").action();
              for (const auto &system : dotio::game_systems)
                  if (system.row) {
                      menu_row(application, system.label).action();
                      menu_row(application, system.label).action();
                  }
              REQUIRE(application.game_tick().all_enabled());
          }) == 0x82889a2ae194adb5ull);
}

TEST_CASE("while paused, AIDS shows the last update of the enemy and the bodies chosen now") {
    kinetra::Camera2D camera;
    auto application = started(camera);
    application->time().set_paused(true);
    application->advance(dotio::Application::tick_seconds, {}, camera);
    auto &enemies = application->simulation().get_enemies();
    std::vector<std::size_t> awake;
    for (std::size_t slot = 0; slot < enemies.get_size(); ++slot)
        if (enemies[slot].is_active && !enemies[slot].frozen)
            awake.push_back(slot);
    REQUIRE(awake.size() >= 2);
    const auto positions = [&] {
        std::vector<kinetra::Vec2> result;
        for (const auto slot : awake)
            result.push_back(enemies[slot].body.position);
        return result;
    };
    const auto before = positions();
    menu_row(*application, "LAYERS").action();
    menu_row(*application, "AIDS").action();
    const auto shows_aids = [&](std::size_t slot) {
        const auto &enemy = enemies[slot];
        CHECK(enemy.aided);
        CHECK_FALSE(enemy.sensed_cells().empty());
        CHECK((enemy.steering() == kinetra::Vec2{} || enemy.wanted() != kinetra::Vec2{}));
    };
    for (const auto slot : {awake[0], awake[1]}) {
        CAPTURE(slot);
        application->select_enemy(dotio::to_world(enemies[slot].body.position));
        REQUIRE(application->selected_enemy() == &enemies[slot]);
        application->advance(dotio::Application::tick_seconds, {}, camera);
        shows_aids(slot);
    }
    menu_row(*application, "ALL BODIES").action();
    application->advance(dotio::Application::tick_seconds, {}, camera);
    for (const auto slot : awake)
        shows_aids(slot);
    CHECK_MESSAGE(positions() == before, "a paused world moved");
}

TEST_CASE("AIDS lists its parts while it is on and aids the selected enemy or every one") {
    kinetra::Camera2D camera;
    auto application = started(camera);
    menu_row(*application, "LAYERS").action();
    menu_row(*application, "AIDS").action();
    REQUIRE(application->layers.selected(dotio::Layer::aids));
    const auto labels = menu_labels(*application);
    CHECK(std::vector<std::string>(labels.begin() + 5, labels.begin() + 10) ==
          std::vector<std::string>{"ENCOUNTER", "WANTED", "TRAIL", "SENSING", "ALL BODIES"});
    for (const auto &[label, color] :
         {std::pair{"ENCOUNTER", dotio::layer_color::encounter},
          std::pair{"WANTED", dotio::layer_color::wanted}, std::pair{"TRAIL", dotio::layer_color::trail},
          std::pair{"SENSING", dotio::layer_color::sensing}}) {
        CAPTURE(label);
        const auto row = menu_row(*application, label);
        CHECK((row.depth == 2 && row.active() && row.swatch && row.swatch->r == color.r &&
               row.swatch->g == color.g && row.swatch->b == color.b));
    }
    CHECK_FALSE(menu_row(*application, "ALL BODIES").active());
    const auto aided = [&] {
        int count = 0;
        for (const auto &enemy : application->simulation().get_enemies())
            count += enemy.aided;
        return count;
    };
    application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK(aided() == 0);
    const auto slot = select_first(*application);
    application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK(aided() == 1);
    CHECK(application->simulation().get_enemies()[slot].aided);
    CHECK_FALSE(application->simulation().get_enemies()[slot].sensed_cells().empty());
    menu_row(*application, "ALL BODIES").action();
    application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK(aided() > 1);
    application->debug = false;
    application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK(aided() == 0);
}

TEST_CASE("an aided enemy keeps a trail and LOCKED keeps the camera on it unless the ghost camera is on") {
    kinetra::Camera2D camera;
    auto application = started(camera);
    application->layers.select(dotio::Layer::aids);
    const auto slot = select_first(*application);
    auto &enemy = application->simulation().get_enemies()[slot];
    application->camera_locked = true;
    for (int update = 0; update < 240; ++update) {
        application->advance(dotio::Application::tick_seconds, {}, camera);
        REQUIRE(application->selected_enemy() == &enemy);
        REQUIRE(application->camera_target() == &enemy);
        CHECK(camera.position == dotio::to_world(enemy.body.position));
    }
    const auto *trail = application->trail(slot);
    REQUIRE(trail);
    CHECK(trail->times().back() - trail->times().front() <= dotio::Application::trail_seconds);
    CHECK(trail->times().back() - trail->times().front() >= dotio::Application::trail_seconds - 0.05);
    CHECK(kinetra::distance(trail->points().back(),
                            enemy.body.position + application->simulation().world_offset()) <=
          kinetra::length(enemy.body.velocity) * 2 + 0.01f);
    CHECK(application->inspect_enemy()->lock == std::optional<bool>(true));
    application->ghost = true;
    application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK(application->camera_target() == nullptr);
    CHECK(camera.position == dotio::to_world(application->simulation().get_ghost().body.position));
    application->ghost = false;
    application->clear_selected_enemy();
    application->advance(dotio::Application::tick_seconds, {}, camera);
    CHECK(camera.position == dotio::to_world(application->simulation().get_player().body.position));
    CHECK(application->trail(slot) == nullptr);
}

TEST_CASE("LEGENDARY's enemies take four hits, one per bolt, and its world starts with its preset (#941)") {
    const auto difficulty = dotio::Difficulty::legendary;
    const auto constructed = std::make_unique<dotio::Simulation>(difficulty);
    CHECK(constructed->settings() == dotio::settings_for(difficulty));
    CHECK(dotio::settings_for(difficulty).name == "LEGENDARY");
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42, difficulty);
    CHECK(world->settings() == dotio::settings_for(difficulty));
    open_map(world->grid());
    auto &enemy = world->get_enemies()[0];
    enemy.reset();
    enemy.body.position = {850, 550};
    world->get_player().body.position = {550, 550};
    world->get_player().health = 50;
    const int kills = world->get_player().kills;
    CHECK(enemy.hits_remaining == 4);
    for (int shot = 1; shot <= 4; ++shot) {
        world->add_bolt({550, 550}, {600, 0});
        world->update_bolts(1);
        CHECK(enemy.hits_remaining == 4 - shot);
        CHECK(enemy.is_active == (shot < 4));
        CHECK(world->get_player().kills == kills + (shot == 4));
    }
    world->reset();
    CHECK(world->difficulty_settings().name == "LEGENDARY");
}

TEST_CASE("LEGENDARY's enemies fire sooner, faster and move faster than HARD's, and still pursue") {
    const auto hard = encounter(dotio::Difficulty::hard), legendary = encounter(dotio::Difficulty::legendary);
    CHECK(legendary.cooldown < hard.cooldown);
    CHECK(legendary.speed > hard.speed);
    CHECK(legendary.acceleration > hard.acceleration);
    CHECK(legendary.shots >= hard.shots);
    CHECK(legendary.pursuing);
}

TEST_CASE("each difficulty is at least as hard as the one before it on every value, LEGENDARY last") {
    REQUIRE(dotio::difficulty_presets.size() == 4);
    CHECK(dotio::difficulty_presets.back().name == "LEGENDARY");
    for (std::size_t level = 1; level < dotio::difficulty_presets.size(); ++level) {
        const auto &easier = dotio::difficulty_presets[level - 1];
        const auto &harder = dotio::difficulty_presets[level];
        INFO(easier.name, " then ", harder.name);
        CHECK(harder.active_spawn_limit > easier.active_spawn_limit);
        CHECK(harder.enemy_hits > easier.enemy_hits);
        CHECK(harder.spawn_rate_multiplier > easier.spawn_rate_multiplier);
        CHECK(harder.crowd_load_multiplier < easier.crowd_load_multiplier);
        CHECK(harder.spawn_spacing < easier.spawn_spacing);
        CHECK(harder.movement_multiplier > easier.movement_multiplier);
        CHECK(harder.fire_interval_multiplier < easier.fire_interval_multiplier);
        CHECK(harder.projectile_speed > easier.projectile_speed);
        CHECK(harder.prediction >= easier.prediction);
        CHECK(harder.pursuit_cycles > easier.pursuit_cycles);
        CHECK(harder.kill_gift_chance <= easier.kill_gift_chance);
    }
}

TEST_CASE("every difficulty's name parses back to it, and a name past LEGENDARY is refused") {
    for (std::size_t level = 0; level < dotio::difficulty_count; ++level) {
        std::string name(dotio::difficulty_presets[level].name);
        std::ranges::transform(name, name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        CHECK(dotio::parse_difficulty(name) == static_cast<dotio::Difficulty>(level));
    }
    for (const auto *name : {"epic", "LEGENDARY", "legend", ""})
        CHECK_THROWS_AS(dotio::parse_difficulty(name), std::invalid_argument);
    CHECK_THROWS_AS(dotio::settings_for(static_cast<dotio::Difficulty>(dotio::difficulty_count)),
                    std::invalid_argument);
    CHECK_THROWS_AS(dotio::Balance(static_cast<dotio::Difficulty>(dotio::difficulty_count)),
                    std::invalid_argument);
}

TEST_CASE("one seed at LEGENDARY gives the same game twice, and not HARD's game" *
          doctest::test_suite("long")) {
    const auto legendary = scripted_run(42, 20, nullptr, dotio::Difficulty::legendary);
    CHECK(legendary == scripted_run(42, 20, nullptr, dotio::Difficulty::legendary));
    CHECK(legendary != scripted_run(42, 20, nullptr, dotio::Difficulty::hard));
}

TEST_CASE("every row of every section and list of the debug menu has its own valid id (#424)") {
    dotio::Application application(42);
    const auto found = kinetra_lab::testing::menu_ids([&] { return application.debug_entries(); });
    for (const auto &problem : found.problems)
        FAIL_CHECK(problem);
    CHECK(found.labels.size() > 30);
    CHECK(found.labels.contains("dotio.systems.move_enemies"));
}
