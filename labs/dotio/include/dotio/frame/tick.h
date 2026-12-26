#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/pipeline.h>
#include <kinetra/view/debug_steer.h>

#include <array>

namespace dotio {
class Simulation;

struct TickInput {
    kinetra::Vec2 heading{};
    bool shoot{};
    bool invulnerable{};
};

struct TickContext {
    Simulation &simulation;
    const TickInput &input;
    kinetra::Vec2 &aim;
    bool decided{};
};

struct MovePlayer {
    void run(TickContext &tick);
};
struct StreamWindow {
    void run(TickContext &tick);
};
struct ConstrainPlayer {
    void run(TickContext &tick);
};
struct ShootBolt {
    void run(TickContext &tick);
};
struct Decide {
    void run(TickContext &tick);
};
struct PassEnemies {
    void run(TickContext &tick);
};
struct MoveEnemies {
    void run(TickContext &tick);
};
struct MoveCrates {
    void run(TickContext &tick);
};
struct TakeGifts {
    void run(TickContext &tick);
};
struct MoveBolts {
    void run(TickContext &tick);
};
struct MoveArrows {
    void run(TickContext &tick);
};
struct ClampPlayer {
    void run(TickContext &tick);
};

using GameTick = kinetra::Pipeline<TickContext, MovePlayer, StreamWindow, ConstrainPlayer, ShootBolt,
                                   kinetra::Every<3, Decide>, PassEnemies, MoveEnemies, MoveCrates, TakeGifts,
                                   MoveBolts, MoveArrows, ClampPlayer>;

inline constexpr std::array<kinetra::SystemSwitch, GameTick::size> game_systems{{
    {"MOVE PLAYER", 0},
    {"STREAM WINDOW", 1},
    {"CONSTRAIN PLAYER", 2},
    {"SHOOT BOLT", 3},
    {"DECIDE", 4},
    {"PASS ENEMIES", 5, false},
    {"MOVE ENEMIES", 6},
    {"MOVE CRATES", 7},
    {"TAKE GIFTS", 8, false},
    {"MOVE BOLTS", 9},
    {"MOVE ARROWS", 10},
    {"CLAMP PLAYER", 11},
}};

inline constexpr std::size_t decide_system = 4;
static_assert(game_systems[decide_system].label == "DECIDE" &&
              game_systems[decide_system].index == decide_system);
}
