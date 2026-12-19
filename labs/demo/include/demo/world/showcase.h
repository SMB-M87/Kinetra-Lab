#pragma once

#include "demo/world/agent.h"
#include "demo/world/showcase_legs.h"
#include "demo/world/showcase_scripts.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace demo {

class Showcase {
  public:
    static Showcase shuttle(std::vector<std::vector<kinetra::Vec2>> stops, Turn turn, float pause);
    static Showcase roam(std::size_t agents, kinetra::Aabb area, float pause, std::uint32_t seed);
    static Showcase follow(std::vector<Lure> lures, std::vector<Slot> slots, bool rotate);

    std::size_t agent_count() const { return legs_.size(); }
    kinetra::Vec2 lure_position(std::size_t index) const;
    std::size_t lure_count() const;
    std::span<const kinetra::Vec2> lure_loop(std::size_t index) const;
    std::optional<kinetra::Vec2> stop(std::size_t index) const;
    std::span<const kinetra::Vec2> stops(std::size_t index) const;
    kinetra::Vec2 slot_target(std::size_t index) const;
    kinetra::Vec2 slot_position(std::size_t index) const;
    std::optional<kinetra::Vec2> tracking_velocity(std::size_t index, const Agent &agent,
                                                   kinetra::Vec2 position, float max_speed) const;

    std::span<const std::size_t> update(float dt, std::span<Agent> agents, const SlotKeeping &keeping = {});
    void release(std::size_t index);

    void store_state(kinetra::StateWriter &out) const;
    static Showcase restored_state(kinetra::StateReader &in);

  private:
    using Script = std::variant<ShuttleScript, RoamScript, FollowScript>;

    Script script_;
    bool tracking_{};
    ShowcaseLegs legs_;

    Showcase(Script script, float held);
};

}
