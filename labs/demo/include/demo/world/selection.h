#pragma once

#include "demo/world/agent.h"
#include "demo/world/body_store.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <optional>
#include <span>

namespace demo {

class Selection {
  public:
    static constexpr float reach = 1;

    std::optional<kinetra::Vec2> home() const { return home_; }

    bool pick(std::span<const Agent> agents, const BodyStore &bodies, kinetra::Vec2 point);
    void choose(const Agent &agent) { home_ = agent.home(); }
    void clear() { home_.reset(); }
    void translate(kinetra::Vec2 offset) {
        if (home_ && offset.x != 0)
            home_->x += offset.x;
        if (home_ && offset.y != 0)
            home_->y += offset.y;
    }
    bool holds(const Agent &agent) const { return home_ && agent.home() == *home_; }
    std::optional<std::size_t> index(std::span<const Agent> agents) const;

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::optional<kinetra::Vec2> home_;
};
}
