// Times a cornered enemy: one that recovers two cells from a standing or walking player in an
// arena without a shelter, so that every shelter search finds nothing. The statistics of seeded
// games, which kinetra_dotio_behavior_benchmark reported beside this table, are kinetra_bench's
// now, through Dotio's adapter (dotio/testing/bench_adapter.h). Usage:
//
//   kinetra_dotio_cornered_benchmark [--updates N]
#include "dotio/application.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/arguments.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
constexpr int rows = dotio::Grid::rows, columns = dotio::Grid::columns;
constexpr float cell = 100; // Legacy pixels per grid cell.
/// Updates per simulated second; Dotio's fixed update rate.
constexpr int ticks_per_second = static_cast<int>(dotio::Application::real_time_ups);
using State = dotio::testing::AiState;
using dotio::testing::state_of;

double ratio(double part, double whole) {
    return whole > 0 ? part / whole : 0;
}

// --- Cornered enemy. -------------------------------------------------------------------

/// Wall time of a cornered enemy's updates.
struct Timing {
    int updates{};
    double seconds{}, slowest{};
    bool recovering{};
};

/// Plays `updates` fixed updates of an enemy that recovers two cells from the player, in an
/// arena with a wall only along its border: every cell is in the player's sight, so each
/// shelter search finds nothing. The player stands, or walks three cells to and fro, which
/// changes its cell about once a second. Decisions every third update, as in the game.
Timing cornered(dotio::Difficulty difficulty, int updates, bool walking) {
    dotio::Simulation world(difficulty);
    auto &grid = world.grid();
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
            grid.set_cell(row, column, row == 0 || column == 0 || row == rows - 1 || column == columns - 1);
    // The middle cell's center: the integer halves pick the cell.
    const int middle_column = columns / 2, middle_row = rows / 2;
    const kinetra::Vec2 center{(float(middle_column) + 0.5f) * cell, (float(middle_row) + 0.5f) * cell};
    world.set_player(dotio::Player(&world, center, 0));
    world.add_enemy(center + kinetra::Vec2{0, 2 * cell}, center, 9);
    auto &enemy = world.get_enemies()[0];
    enemy.initialize();
    // Out of arrows, in sight and with hits to spare: it stays in recovery and searches at
    // every decision, because the player is within 2.5 cells.
    for (int i = 0; i < 10; ++i)
        enemy.weapon().fire();
    dotio::testing::enter(enemy, State::recover);
    Timing timing{updates};
    for (int update = 0; update < updates; ++update) {
        if (walking)
            world.get_player().body.position =
                center + kinetra::Vec2{1.5f * cell * std::sin(float(update) / ticks_per_second), 0};
        enemy.hits_remaining = 2;
        const auto started = std::chrono::steady_clock::now();
        if (update % 3 == 0 && enemy.is_active && !enemy.frozen)
            enemy.tick();
        dotio::testing::enemy_update(world, 1, true);
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - started;
        timing.seconds += took.count();
        timing.slowest = std::max(timing.slowest, took.count());
    }
    timing.recovering = state_of(enemy) == State::recover;
    return timing;
}

void report_cornered(int updates) {
    std::printf("\n| Cornered enemy, no shelter | Updates | Time per update (µs) | Slowest update (ms) |\n"
                "| --- | --- | --- | --- |\n");
    for (const bool walking : {false, true}) {
        const auto timing = cornered(dotio::Difficulty::medium, updates, walking);
        if (!timing.recovering)
            throw std::runtime_error("The cornered enemy left its recovery");
        std::printf("| %s | %d | %.1f | %.2f |\n", walking ? "Player walking" : "Player standing",
                    timing.updates, 1e6 * ratio(timing.seconds, timing.updates), 1e3 * timing.slowest);
    }
}

/// The updates of `--updates N`, or a minute's by default.
int parse_updates(int argc, char **argv) {
    constexpr std::string_view usage = "Usage: kinetra_dotio_cornered_benchmark [--updates N]";
    if (argc == 1)
        return 60 * ticks_per_second;
    if (argc != 3 || std::string_view(argv[1]) != "--updates")
        throw std::invalid_argument(std::string(usage));
    return kinetra_lab::number_argument<int>(
        argv[2], "--updates needs a whole number from 1: " + std::string(argv[2]), 1);
}
} // namespace

int main(int argc, char **argv) {
    try {
        report_cornered(parse_updates(argc, argv));
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
