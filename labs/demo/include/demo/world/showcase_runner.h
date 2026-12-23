#pragma once

#include "demo/world/agent.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/showcase.h"
#include "demo/world/tick.h"

#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <optional>
#include <span>

namespace demo {

class ShowcaseRunner {
  public:
    const std::optional<Showcase> &showcase() const { return showcase_; }

    void start(Showcase showcase, std::span<Agent> agents, PassingAdapter &passing,
               std::size_t undirected = 0);
    void stop() { showcase_.reset(); }
    bool directs(std::size_t index) const { return showcase_ && index < showcase_->agent_count(); }
    void release(std::size_t index);

    void run(TickContext &tick);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::optional<Showcase> showcase_;

    void advance(float dt, std::span<Agent> agents, PassingAdapter &passing, const SlotKeeping &keeping = {});
};
}
