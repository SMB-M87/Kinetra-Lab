#pragma once

#include "dotio/ai/tracker.h"
#include "dotio/difficulty.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/player.h"

#include <kinetra/simulation/events.h>
#include <kinetra/simulation/passing_coordinator.h>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace dotio {
class Grid;

class EnemyPassing {
  public:
    bool on() const { return on_; }
    void set(bool on, Tracker<Enemy> &enemies, const Grid &grid);
    void step(Tracker<Enemy> &enemies, const Player &player, const Grid &grid, const EnemyTuning &tuning,
              const DifficultySettings &settings);
    void end(Tracker<Enemy> &enemies, const Grid &grid, bool replan);
    void stop(Tracker<Enemy> &enemies, const Grid &grid) {
        end(enemies, grid, false);
        on_ = false;
    }
    void clear_events() { events_.clear(); }
    std::vector<kinetra::PassingPlanState> plans() const { return coordinator_.plans(); }
    std::span<const kinetra::PassingEvent> events() const { return events_.events(); }

  private:
    bool on_{};
    kinetra::PassingCoordinator coordinator_;
    std::array<std::uint64_t, 666> generations_{};
    kinetra::EventLog<kinetra::PassingEvent> events_;

    void record(std::span<const kinetra::PassingEvent> events);
};
}
