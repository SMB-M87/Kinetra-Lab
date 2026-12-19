#pragma once

#include "demo/world/agent.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <span>
#include <vector>

namespace demo {

class ShowcaseLegs {
  public:
    ShowcaseLegs(std::size_t count, float held) : legs_(count, Leg{held, false}) {}

    std::size_t size() const { return legs_.size(); }
    float held(std::size_t index) const { return legs_.at(index).held; }
    bool released(std::size_t index) const { return legs_.at(index).released; }
    std::span<const std::size_t> commanded() const { return commanded_; }

    void begin(float dt, std::span<const Agent> agents);
    void release(std::size_t index) { legs_.at(index).released = true; }
    template <class Goal> void send(std::size_t index, Agent &agent, Goal &&goal) {
        if (!agent.active())
            return;
        commanded_.push_back(index);
        legs_[index].held = 0;
        agent.retarget(goal());
    }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    struct Leg {
        float held{};
        bool released{};
    };

    std::vector<Leg> legs_;
    std::vector<std::size_t> commanded_;
};
}
