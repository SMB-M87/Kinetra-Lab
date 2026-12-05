// Metamorphic relations of Dotio on short scenarios (#243, step 11).
//
// Each case builds an authored arena, rooms carved into a grid of walls with the player standing
// out of sight in one of them, wakes enemies in pursuit at their starts, and runs the world
// update by update as the application does, the decision tick before every third update. The
// pursuers follow routes to the player and turn to attack when they see it. The case runs the
// arena as authored and transformed: turned by quarter turns about the grid's center, moved by
// whole cells, or with its enemies in other pool slots. The transformed arena is the same game,
// so the run must give the transformed outcome (the design's pursuit statistics, here per
// enemy): each enemy's sighting, the update at which it turns to attack, within 3 updates
// (0.05 s, the i4sim convergence checks' tolerance), the same passing plans and their ends, the
// same updates with contact, and the closest approach within 2 legacy pixels.
//
// Pursuit is deterministic; path wander is not: a path wanderer aims at a random point around
// its waypoint every update, 100 legacy pixels across and 40 high, from one stream drawn in pool
// order, so a turned or relabeled arena of wanderers is another game by its rule. One case
// shows that as a finding.
//
// A move of the arena by whole 16-cell steps is what a shift of the resident window does to
// every position an enemy sees (Simulation::stream_around_player() moves every object by the
// shift and regenerates the grid), so it stands for the design's window shift: an enemy sees
// window coordinates and the grid alone.
//
// A relation that fails beyond its tolerance is a finding; such a case is named `finding:` and
// marked should_fail, with the run that shows it, until a change fixes it. KINETRA_PRINT_GOLDEN=1
// prints each arena's sightings and closest approach, authored and transformed.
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

/// Updates within which an enemy's arrival must agree: 0.05 s at 60 updates per second.
constexpr int arrival_tolerance_updates = 3;
/// Legacy pixels within which the closest approach of two enemies must agree.
constexpr float approach_tolerance = 2;
/// Legacy pixels by which an enemy may leave its transformed authored position before the
/// report names the update, for a reader who looks for where two runs part.
constexpr float divergence = 1;
/// A route enemy's distance from its goal within which a wanderer has arrived, as in the
/// passing suite: a path wanderer passes a waypoint within two thirds of a cell and sways
/// around it.
constexpr float arrival = 70;
/// The last row and column of the grid.
constexpr int last = Grid::rows - 1;
static_assert(Grid::rows == Grid::columns, "A quarter turn maps the grid onto itself only when it is square");

/// A grid cell.
struct Cell {
    int row, column;
};

/// The cell at the grid's center: where the player of a wander arena stands sealed, away from
/// every arena transformed.
constexpr Cell center_cell{Grid::rows / 2, Grid::columns / 2};

/// Cells from `first` through `last`, both included: a room.
struct Room {
    Cell first, last;
};

/// One enemy's trip: its start and goal cells.
struct Trip {
    Cell start, goal;
};

/// An authored arena: its rooms, the player's cell, its enemies' trips, whether passing is
/// on, and how many updates it runs. With a player, every enemy pursues it from its trip's
/// start, and the trip's goal is unused; without one, the player stands sealed at the grid's
/// center and every enemy wanders along a route to its goal.
struct Arena {
    std::string_view name;
    std::vector<Room> rooms;
    std::optional<Cell> player;
    std::vector<Trip> trips;
    bool passing{true};
    int updates{2400};
    /// The path switches of #247: today's routes by default.
    dotio::PathSettings paths{};
};

/// How an arena is transformed: turned clockwise as drawn (Y down) by quarter turns about the
/// grid's center, then moved by whole cells; its enemies in reverse pool slots.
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

/// A position in legacy pixels, transformed as its cell is: (x, y) goes to (W - y, x) per
/// quarter turn, W the grid's width.
Vec2 transformed(Vec2 point, const Transform &transform) {
    constexpr float width = float(Grid::columns) * Grid::cell_size;
    for (int turn = 0; turn < transform.quarter_turns; ++turn)
        point = {width - point.y, point.x};
    return point + Vec2{float(transform.offset.column), float(transform.offset.row)} * Grid::cell_size;
}

/// What a run gives the comparison, per enemy of the authored arena.
struct Outcome : kinetra_lab::testing::PassingTally {
    /// Per enemy, the first update after which a pursuer attacks, or a wanderer is within
    /// `arrival` of its goal; negative for one that never does.
    std::vector<int> arrival_updates;
    /// Updates until every enemy arrived, or the whole run: the closest approach, the contacts
    /// and the passing plans count over these. An attacker's later moves are another subject.
    int pursuit_updates{};
    std::size_t contact_updates{};
    float closest{std::numeric_limits<float>::infinity()};
    /// Per update, every enemy's position, in the frame the run ran in.
    std::vector<std::vector<Vec2>> positions;
};

/// Runs `arena` transformed by `transform`.
Outcome run(const Arena &arena, const Transform &transform) {
    auto world = std::make_unique<dotio::Simulation>();
    world->initialize(42);
    world->grid().fill(1);
    for (const auto &room : arena.rooms) {
        const auto a = transformed(room.first, transform), b = transformed(room.last, transform);
        carve(world->grid(), std::min(a.row, b.row), std::min(a.column, b.column), std::max(a.row, b.row),
              std::max(a.column, b.column));
    }
    // Without a player in the arena, it stands sealed where no enemy sees it.
    const auto player = arena.player ? transformed(*arena.player, transform) : center_cell;
    carve(world->grid(), player.row, player.column, player.row, player.column);
    world->get_player().body.position = cell_center(player.row, player.column);
    world->enemy_tuning().wander = dotio::WanderMode::path;
    world->enemy_tuning().paths = arena.paths;
    // A pursuit must not give up before its enemy sees the player.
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
        // Each enemy's fear goes with it, not with its slot: it sets how far an attacker keeps
        // off the player, and initialize() draws it per slot.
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

/// How far a transformed run gets from its authored run transformed alike: the largest
/// distance of an enemy from its transformed authored position during the pursuit and in the
/// three seconds after it, and the first update at which it exceeds `divergence`.
struct Parting {
    float pursuit{}, after{};
    std::optional<std::size_t> first;
};

/// Updates after the pursuit over which Parting::after looks: three seconds.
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

/// Requires of `arena` that its run transformed by `transform` gives its authored run, within
/// the tolerances.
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
    // One enemy alone has no closest approach.
    if (std::isfinite(base.closest))
        CHECK_MESSAGE(std::abs(other.closest - base.closest) <= approach_tolerance,
                      "The closest approach differs");
}

/// The arena of the pursuits around corners: a start room, a corridor four cells wide down
/// from it and a room at its end, where the player stands out of sight of the start room.
std::vector<Room> corner_rooms() {
    return {{{20, 10}, {26, 30}}, {{26, 27}, {60, 30}}, {{57, 27}, {63, 60}}};
}

/// One enemy pursues the player around two corners.
Arena pursuit_around_corners() {
    return {"pursuit around corners", corner_rooms(), Cell{60, 56}, {{{23, 12}, {}}}};
}

/// Two enemies pursue the player around two corners, one behind the other.
Arena pursuit_in_column() {
    return {"pursuit in a column", corner_rooms(), Cell{60, 56}, {{{23, 12}, {}}, {{23, 14}, {}}}};
}

/// Two enemies pursue the player from both ends of a corridor four cells wide into a niche
/// three cells wide off its middle, which bends to where the player stands, so they meet at
/// its mouth.
Arena pursuit_from_both_ends(bool passing = true) {
    return {passing ? "pursuit from both ends" : "pursuit from both ends without passing",
            {{{23, 10}, {26, 70}}, {{27, 39}, {35, 41}}, {{33, 42}, {35, 50}}},
            Cell{34, 49},
            {{{24, 12}, {}}, {{24, 68}, {}}},
            passing};
}

/// Two path wanderers head-on in an open room, passing in agreed lanes, as in the passing suite.
Arena wanderers_head_on() {
    return {"wanderers head-on",
            {{{20, 10}, {26, 50}}},
            std::nullopt,
            {{{23, 14}, {23, 46}}, {{23, 46}, {23, 14}}}};
}

/// Checks `transform` on every pursuit arena, its enemies' routes smoothed and followed as
/// `paths` asks.
void check_every_arena(std::string_view name, const Transform &transform,
                       const dotio::PathSettings &paths = {}) {
    for (auto arena : {pursuit_around_corners(), pursuit_in_column(), pursuit_from_both_ends(),
                       pursuit_from_both_ends(false)}) {
        arena.paths = paths;
        check_relation(name, arena, transform);
    }
}

/// Dotio's choice of path smoothing (#247, step 6): fillets followed by pure pursuit.
constexpr dotio::PathSettings smoothed_paths{.smoothing = kinetra::PathSmoothing::fillet, .pursuit = true};
} // namespace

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

TEST_CASE("finding: path wanderers sway wider along x than along y, so a turned arena is another game" *
          doctest::should_fail()) {
    // Wander::execute aims a path wanderer at a random point around its waypoint, 100 legacy
    // pixels across and 40 high, whatever its heading, and draws it every update from one
    // stream in pool order: the authored head-on room and its quarter turn part from the third
    // update on and end with other arrivals and contacts. A rule of the original game; whether
    // it stays is the user's decision.
    check_relation("quarter turn", wanderers_head_on(), {1});
}
