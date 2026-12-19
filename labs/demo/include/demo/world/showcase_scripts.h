#pragma once

#include "demo/world/agent.h"
#include "demo/world/showcase_legs.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace demo {

enum class Turn {
    together,
    alone,
};

struct Lure {
    std::vector<kinetra::Vec2> loop;
    float speed{};
    float start{};
};

struct Slot {
    std::size_t lure{};
    kinetra::Vec2 offset;
};

struct SlotKeeping {
    bool assign{};
    bool track{};
    std::span<const kinetra::Vec2> positions;
};

class ShuttleScript {
  public:
    ShuttleScript(std::vector<std::vector<kinetra::Vec2>> stops, Turn turn, float pause);

    std::size_t agent_count() const { return stops_.size(); }
    float pause() const { return pause_; }
    kinetra::Vec2 stop(std::size_t index) const { return stops_.at(index)[next_.at(index)]; }
    std::span<const kinetra::Vec2> stops(std::size_t index) const { return stops_.at(index); }

    void update(float dt, std::span<Agent> agents, ShowcaseLegs &legs);

    void store_state(kinetra::StateWriter &out) const;
    static ShuttleScript restored_state(kinetra::StateReader &in);

  private:
    std::vector<std::vector<kinetra::Vec2>> stops_;
    std::vector<std::size_t> next_;
    Turn turn_;
    float pause_;
    float group_held_;
    std::size_t turns_{};

    void send(std::size_t index, Agent &agent, ShowcaseLegs &legs);
};

class RoamScript {
  public:
    RoamScript(std::size_t agents, kinetra::Aabb area, float pause, std::uint32_t seed);

    std::size_t agent_count() const { return agents_; }
    float pause() const { return pause_; }

    void update(float dt, std::span<Agent> agents, ShowcaseLegs &legs);

    void store_state(kinetra::StateWriter &out) const;
    static RoamScript restored_state(kinetra::StateReader &in);

  private:
    std::size_t agents_;
    kinetra::Aabb area_;
    float pause_;
    std::mt19937 random_;
};

class FollowScript {
  public:
    FollowScript(std::vector<Lure> lures, std::vector<Slot> slots, bool rotate);

    std::size_t agent_count() const { return slots_.size(); }
    kinetra::Vec2 lure_position(std::size_t index) const;
    std::size_t lure_count() const { return lures_.size(); }
    std::span<const kinetra::Vec2> lure_loop(std::size_t index) const { return lures_.at(index).loop; }
    std::size_t slot_of(std::size_t index) const { return slot_of_.at(index); }
    kinetra::Vec2 slot_target(std::size_t index) const;
    kinetra::Vec2 slot_position(std::size_t index) const;
    kinetra::Vec2 tracking_velocity(std::size_t index, kinetra::Vec2 position, float max_speed) const;

    void update(float dt, std::span<Agent> agents, ShowcaseLegs &legs, const SlotKeeping &keeping = {});

    static constexpr float tracking_gain = 2;
    static constexpr double reassign_margin = 0.1;

    void store_state(kinetra::StateWriter &out) const;
    static FollowScript restored_state(kinetra::StateReader &in);

  private:
    static constexpr float follow_interval = 0.25f;
    static constexpr float follow_lead = 0.5f;

    std::vector<Lure> lures_;
    std::vector<Slot> slots_;
    bool rotate_;
    std::vector<std::size_t> slot_of_;
    std::vector<float> loop_lengths_;
    std::vector<std::vector<float>> segment_lengths_;
    std::vector<float> travelled_;
    double command_due_{};

    bool command_due(float dt);

    std::pair<kinetra::Vec2, kinetra::Vec2> along(std::size_t lure, float distance) const;
    kinetra::Vec2 slot_at(std::size_t slot, float ahead) const;
    void assign(std::span<const kinetra::Vec2> positions);
};
}
