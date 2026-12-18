#pragma once

#include "demo/world/agent.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/showcase.h"
#include "demo/world/tick.h"

#include <cstddef>
#include <optional>
#include <span>

namespace demo {

class ShowcaseRunner {
  public:
    const std::optional<Showcase> &showcase() const { return showcase_; }

    void start(Showcase showcase, std::span<Agent> agents, PassingAdapter &passing);
    void stop() { showcase_.reset(); }
    void release(std::size_t index);

    void run(TickContext &tick);

  private:
    std::optional<Showcase> showcase_;

    void advance(float dt, std::span<Agent> agents, PassingAdapter &passing, const SlotKeeping &keeping = {});
};
}
