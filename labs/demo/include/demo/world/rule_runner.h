#pragma once

#include "demo/world/body_store.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/population.h"
#include "demo/world/scene_layout.h"
#include "demo/world/selection.h"
#include "demo/world/terrain_streamer.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace demo {

struct RuleWorld {
    BodyStore &bodies;
    const TerrainStreamer &terrain;
    Population &population;
    PassingAdapter &passing;
    Selection &selection;
};

struct Traveller {
    kinetra::BodyHandle body{};
    std::size_t rule{};
    std::size_t next{};
    float waited{};
    bool arrived{};
};

bool entrance_open(const EnterPlan &enter, float radius, std::span<const kinetra::Body> walls);

class RuleRunner {
  public:
    static constexpr std::size_t most_agents = 200;

    RuleRunner() = default;
    RuleRunner(std::vector<RulePlan> rules, float radius, std::uint32_t seed);

    std::span<const RulePlan> rules() const { return rules_; }
    std::span<const Traveller> travellers() const { return travellers_; }

    bool run(float dt, const RuleWorld &world);
    void stop() { *this = {}; }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    std::vector<RulePlan> rules_;
    std::vector<std::uint64_t> entered_;
    std::vector<Traveller> travellers_;
    float radius_{};
    std::uint32_t seed_{};
    double elapsed_{};

    bool send_on(float dt, const RuleWorld &world);
    bool let_in(float dt, const RuleWorld &world);
    std::optional<std::size_t> longest_waiting(double ticks_per_second, const std::vector<bool> &full) const;
    std::optional<kinetra::Vec2> free_place(std::size_t rule, const RuleWorld &world) const;
    void enter(std::size_t rule, kinetra::Vec2 place, const RuleWorld &world);
    bool beside_settled(kinetra::Vec2 position, kinetra::Vec2 stop, const BodyStore &bodies) const;
};
}
