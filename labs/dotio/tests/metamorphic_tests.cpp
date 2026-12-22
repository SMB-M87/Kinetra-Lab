#include "dotio/navigation/route.h"
#include "dotio/simulation.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace dotio::testing;

namespace {
using dotio::Grid;
using kinetra::Vec2;

constexpr int arrival_tolerance_updates = 3;
constexpr float approach_tolerance = 2;
constexpr float divergence = 1;
constexpr float arrival = 70;
constexpr int last = Grid::rows - 1;
static_assert(Grid::rows == Grid::columns, "A quarter turn maps the grid onto itself only when it is square");

struct Cell {
    int row, column;
};

constexpr Cell center_cell{Grid::rows / 2, Grid::columns / 2};

struct Room {
    Cell first, last;
};

struct Trip {
    Cell start, goal;
};

struct Arena {
    std::string_view name;
    std::vector<Room> rooms;
    std::optional<Cell> player;
    std::vector<Trip> trips;
    bool passing{true};
    int updates{2400};
    dotio::PathSettings paths{};
};

struct Transform {
    int quarter_turns{};
    Cell offset{};
    bool reverse_slots{};
};

Cell transformed(Cell cell, const Transform &transform) {
    for (int turn = 0; turn < transform.quarter_turns; ++turn)
        cell = {cell.column, last - cell.row};
    return {cell.row + transform.offset.row, cell.column + transform.offset.column};
}

Vec2 transformed(Vec2 point, const Transform &transform) {
    constexpr float width = float(Grid::columns) * Grid::cell_size;
    for (int turn = 0; turn < transform.quarter_turns; ++turn)
        point = {width - point.y, point.x};
    return point + Vec2{float(transform.offset.column), float(transform.offset.row)} * Grid::cell_size;
}

struct Outcome : kinetra_lab::testing::PassingTally {
    std::vector<int> arrival_updates;
    int pursuit_updates{};
    std::size_t contact_updates{};
    float closest{std::numeric_limits<float>::infinity()};
    std::vector<std::vector<Vec2>> positions;
};

Outcome run(const Arena &arena, const Transform &transform) {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42);
    world->grid().fill(1);
    for (const auto &room : arena.rooms) {
        const auto a = transformed(room.first, transform), b = transformed(room.last, transform);
        carve(world->grid(), std::min(a.row, b.row), std::min(a.column, b.column), std::max(a.row, b.row),
              std::max(a.column, b.column));
    }
    const auto player = arena.player ? transformed(*arena.player, transform) : center_cell;
    carve(world->grid(), player.row, player.column, player.row, player.column);
    world->get_player().body.position = cell_center(player.row, player.column);
    world->enemy_tuning().wander = dotio::WanderMode::path;
    world->enemy_tuning().paths = arena.paths;
    world->settings().pursuit_cycles = 1000;
    world->set_passing(arena.passing);
    const auto enemies = arena.trips.size();
    const auto slot = [&](std::size_t enemy) {
        return transform.reverse_slots ? enemies - 1 - enemy : enemy;
    };
    std::vector<Vec2> goals;
    for (std::size_t i = 0; i < enemies; ++i) {
        const auto start = transformed(arena.trips[i].start, transform);
        const auto goal = transformed(arena.trips[i].goal, transform);
        goals.push_back(cell_center(goal.row, goal.column));
        auto &enemy = wake(*world, slot(i), cell_center(start.row, start.column));
        enemy.fear = std::lerp(dotio::Enemy::spawn_fear_min, dotio::Enemy::spawn_fear_max,
                               float(i + 1) / float(enemies + 1));
        if (arena.player) {
            enter(enemy, AiState::pursue);
        } else {
            enemy.route.follow(dotio::plan_route(world->grid(), enemy.body.position, goals.back()));
            REQUIRE(enemy.route.following());
        }
    }
    Outcome result;
    result.arrival_updates.assign(enemies, -1);
    for (int update = 0; update < arena.updates; ++update) {
        if (update % 3 == 2)
            decision_tick(*world);
        enemy_update(*world);
        const bool pursuing =
            std::ranges::any_of(result.arrival_updates, [](int arrived) { return arrived < 0; });
        result.pursuit_updates += pursuing;
        if (pursuing)
            for (const auto &event : world->passing_events())
                result.count(event);
        bool contact = false;
        auto &positions = result.positions.emplace_back(enemies);
        for (std::size_t a = 0; a < enemies; ++a) {
            const auto &enemy = world->get_enemies()[slot(a)];
            positions[a] = enemy.body.position;
            const bool arrived = arena.player ? state_of(enemy) == AiState::attack
                                              : kinetra::distance(enemy.body.position, goals[a]) < arrival;
            if (result.arrival_updates[a] < 0 && arrived)
                result.arrival_updates[a] = update + 1;
            for (std::size_t b = a + 1; b < enemies && pursuing; ++b) {
                const auto &other = world->get_enemies()[slot(b)];
                const float apart = kinetra::distance(enemy.body.position, other.body.position);
                result.closest = std::min(result.closest, apart);
                contact = contact || apart < enemy.body.radius + other.body.radius + 0.5f;
            }
        }
        result.contact_updates += contact;
    }
    return result;
}

std::string describe(const Outcome &outcome) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3);
    for (const auto update : outcome.arrival_updates)
        text << update << ' ';
    text << "| closest " << outcome.closest << " | formed " << outcome.formed << " crossings "
         << outcome.crossings << " completed " << outcome.completed << " obstructed " << outcome.obstructed
         << " other " << outcome.other_ends << " | contact updates " << outcome.contact_updates;
    return text.str();
}

struct Parting {
    float pursuit{}, after{};
    std::optional<std::size_t> first;
};

constexpr std::size_t after_updates = 180;

Parting parting(const Outcome &base, const Outcome &other, const Transform &transform) {
    Parting result;
    const auto end = std::size_t(std::max(base.pursuit_updates, other.pursuit_updates));
    for (std::size_t update = 0; update < std::min(base.positions.size(), end + after_updates); ++update)
        for (std::size_t enemy = 0; enemy < base.positions[update].size(); ++enemy) {
            const float apart = kinetra::distance(other.positions[update][enemy],
                                                  transformed(base.positions[update][enemy], transform));
            auto &farthest = update < end ? result.pursuit : result.after;
            farthest = std::max(farthest, apart);
            if (apart > divergence && !result.first)
                result.first = update + 1;
        }
    return result;
}

std::string describe(const Parting &parting) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3) << "farthest apart " << parting.pursuit << " in the pursuit, "
         << parting.after << " in the 3 s after";
    if (parting.first)
        text << "; more than " << divergence << " from update " << *parting.first;
    return text.str();
}

void check_relation(std::string_view name, const Arena &arena, const Transform &transform) {
    const auto base = run(arena, Transform{});
    const auto other = run(arena, transform);
    std::ostringstream report;
    report << name << " on " << arena.name << "\n    authored:    " << describe(base)
           << "\n    transformed: " << describe(other) << "\n    "
           << describe(parting(base, other, transform));
    if (const char *print = std::getenv("KINETRA_PRINT_GOLDEN"); print && std::string_view(print) == "1")
        MESSAGE(report.str());
    INFO(report.str());
    REQUIRE(std::ranges::none_of(base.arrival_updates, [](int update) { return update < 0; }));
    for (std::size_t enemy = 0; enemy < base.arrival_updates.size(); ++enemy)
        CHECK_MESSAGE((other.arrival_updates[enemy] >= 0 &&
                       std::abs(other.arrival_updates[enemy] - base.arrival_updates[enemy]) <=
                           arrival_tolerance_updates),
                      "Enemy " << enemy << " arrives at another update");
    CHECK(other.formed == base.formed);
    CHECK(other.crossings == base.crossings);
    CHECK(other.completed == base.completed);
    CHECK(other.obstructed == base.obstructed);
    CHECK(other.other_ends == base.other_ends);
    CHECK(other.contact_updates == base.contact_updates);
    if (std::isfinite(base.closest))
        CHECK_MESSAGE(std::abs(other.closest - base.closest) <= approach_tolerance,
                      "The closest approach differs");
}

std::vector<Room> corner_rooms() {
    return {{{20, 10}, {26, 30}}, {{26, 27}, {60, 30}}, {{57, 27}, {63, 60}}};
}

Arena pursuit_around_corners() {
    return {"pursuit around corners", corner_rooms(), Cell{60, 56}, {{{23, 12}, {}}}};
}

Arena pursuit_in_column() {
    return {"pursuit in a column", corner_rooms(), Cell{60, 56}, {{{23, 12}, {}}, {{23, 14}, {}}}};
}

Arena pursuit_from_both_ends(bool passing = true) {
    return {passing ? "pursuit from both ends" : "pursuit from both ends without passing",
            {{{23, 10}, {26, 70}}, {{27, 39}, {35, 41}}, {{33, 42}, {35, 50}}},
            Cell{34, 49},
            {{{24, 12}, {}}, {{24, 68}, {}}},
            passing};
}

Arena wanderers_head_on() {
    return {"wanderers head-on",
            {{{20, 10}, {26, 50}}},
            std::nullopt,
            {{{23, 14}, {23, 46}}, {{23, 46}, {23, 14}}}};
}

void check_every_arena(std::string_view name, const Transform &transform,
                       const dotio::PathSettings &paths = {}) {
    for (auto arena : {pursuit_around_corners(), pursuit_in_column(), pursuit_from_both_ends(),
                       pursuit_from_both_ends(false)}) {
        arena.paths = paths;
        check_relation(name, arena, transform);
    }
}

constexpr dotio::PathSettings smoothed_paths{.smoothing = kinetra::PathSmoothing::fillet, .pursuit = true};
constexpr dotio::PathSettings any_angle_paths{
    .smoothing = kinetra::PathSmoothing::fillet, .any_angle = true, .pursuit = true};
}

TEST_CASE("the arena transforms turn about the grid's center and move by whole cells") {
    CHECK(transformed(Cell{0, 0}, Transform{1}).column == last);
    CHECK(transformed(Cell{0, 0}, Transform{1}).row == 0);
    const auto turned = transformed(cell_center(3, 7), Transform{1});
    CHECK(turned == cell_center(7, last - 3));
    const Cell four = transformed(transformed(transformed(transformed(Cell{3, 7}, {1}), {1}), {1}), {1});
    CHECK(four.row == 3);
    CHECK(four.column == 7);
    CHECK(transformed(cell_center(3, 7), Transform{0, {16, 32}}) == cell_center(19, 39));
}

TEST_CASE("arenas turned by a quarter") {
    check_every_arena("quarter turn", {1});
}

TEST_CASE("arenas turned by a half") {
    check_every_arena("half turn", {2});
}

TEST_CASE("arenas turned by three quarters") {
    check_every_arena("three quarter turns", {3});
}

TEST_CASE("arenas moved by one 16-cell step of the resident window") {
    check_every_arena("window step", {0, {16, 16}});
}

TEST_CASE("arenas moved by many cells") {
    check_every_arena("far move", {0, {64, 80}});
}

TEST_CASE("arenas with their enemies in reverse pool slots") {
    check_every_arena("reverse slots", {0, {}, true});
}

TEST_CASE("with Dotio's path smoothing, arenas turned, moved and in reverse slots play alike (#247)") {
    check_every_arena("smoothed, quarter turn", {1}, smoothed_paths);
    check_every_arena("smoothed, half turn", {2}, smoothed_paths);
    check_every_arena("smoothed, three quarter turns", {3}, smoothed_paths);
    check_every_arena("smoothed, window step", {0, {16, 16}}, smoothed_paths);
    check_every_arena("smoothed, far move", {0, {64, 80}}, smoothed_paths);
    check_every_arena("smoothed, reverse slots", {0, {}, true}, smoothed_paths);
}

TEST_CASE("with any-angle routes, arenas turned, moved and in reverse slots play alike (#247)") {
    check_every_arena("any angle, quarter turn", {1}, any_angle_paths);
    check_every_arena("any angle, half turn", {2}, any_angle_paths);
    check_every_arena("any angle, three quarter turns", {3}, any_angle_paths);
    check_every_arena("any angle, window step", {0, {16, 16}}, any_angle_paths);
    check_every_arena("any angle, far move", {0, {64, 80}}, any_angle_paths);
    check_every_arena("any angle, reverse slots", {0, {}, true}, any_angle_paths);
}

TEST_CASE("finding: path wanderers sway wider along x than along y, so a turned arena is another game" *
          doctest::should_fail()) {
    check_relation("quarter turn", wanderers_head_on(), {1});
}
