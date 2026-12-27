#pragma once

#include "dotio/navigation/cell.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <optional>

namespace dotio {
class Simulation;

struct HunterView {
    kinetra::Vec2 center{};
    kinetra::Vec2 seen_half{};
    kinetra::Vec2 near_half{};
    kinetra::Vec2 active_half{};
};

class Hunts {
  public:
    static constexpr double notice_seconds = 12;

    struct Call {
        math::GridEntry from;
        double arrives{};
        friend bool operator==(const Call &, const Call &) = default;
    };

    const std::optional<Call> &call() const { return call_; }
    std::optional<std::size_t> slot() const { return slot_; }
    void clear() { *this = {}; }
    void step(Simulation &world, const HunterView &view);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t enemy_slots);

  private:
    std::optional<Call> call_;
    std::optional<std::size_t> slot_;
    double rests_since_{};
    bool came_{};

    void keep_near(Simulation &world, const HunterView &view) const;
    void announce(Simulation &world, const HunterView &view);
    void send(Simulation &world, kinetra::Vec2 from);
};
}
