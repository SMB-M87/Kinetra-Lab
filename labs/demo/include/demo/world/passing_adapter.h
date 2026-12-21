#pragma once

#include "demo/world/agent.h"
#include "demo/world/tick.h"

#include <kinetra/simulation/passing_coordinator.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

kinetra::PassingCoordination passing_coordination(const MotionTuning &motion, float dt, float scale);

class PassingAdapter {
  public:
    bool on() const { return on_; }
    void set(bool on, std::span<Agent> agents);
    std::vector<kinetra::PassingPlanState> plans() const { return coordinator_.plans(); }
    std::span<const kinetra::PassingEvent> events() const { return events_; }

    void clear_events() { events_.clear(); }
    void cancel(kinetra::BodyHandle body, std::span<Agent> agents);
    void end(std::span<Agent> agents);
    void translate(kinetra::Vec2 offset);

    void run(TickContext &tick);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, const kinetra::World &world);

  private:
    bool on_{};
    kinetra::PassingCoordinator coordinator_;
    std::vector<kinetra::PassingEvent> events_;
    std::vector<kinetra::BodyHandle> movers_;
    void replan_after(std::span<const kinetra::PassingEvent> events, std::span<Agent> agents) const;
};
}
