#pragma once

#include "demo/world/body_store.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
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
    TerrainStreamer &terrain;
    Population &population;
    PlayerWalker &walker;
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

struct NextGroup {
    double seconds{};
    std::size_t agents{};
};

bool clear_of(const kinetra::Body &wall, const kinetra::Body &body, float touching);

bool entrance_open(const EnterPlan &enter, float radius, std::span<const kinetra::Body> walls);

class RuleRunner {
  public:
    static constexpr std::size_t most_agents = 200;

    RuleRunner() = default;
    RuleRunner(std::vector<RulePlan> rules, std::vector<Door> doors, std::size_t walls, float radius,
               std::uint32_t seed);

    std::span<const RulePlan> rules() const { return rules_; }
    std::span<const Traveller> travellers() const { return travellers_; }
    std::span<const Door> doors() const { return doors_; }
    std::optional<NextGroup> next_group(std::size_t rule, double ticks_per_second) const;
    kinetra::Vec2 entrance_center(std::size_t rule, const TerrainStreamer &terrain) const;
    bool fits(const TerrainStreamer &terrain) const;

    bool run(float dt, const RuleWorld &world);
    void stop() { *this = {}; }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    enum class Hold { none, way, joined };

    std::vector<RulePlan> rules_;
    std::vector<std::uint64_t> entered_;
    std::vector<Traveller> travellers_;
    std::vector<Door> doors_;
    std::size_t walls_{};
    float radius_{};
    std::uint32_t seed_{};
    double elapsed_{};

    std::size_t place_of(const Door &door) const;
    bool move_doors(double ticks_per_second, const RuleWorld &world);
    std::vector<bool> joined(const RuleWorld &world) const;
    bool has_way(const Traveller &traveller, const RuleWorld &world) const;
    std::vector<Hold> holds(const RuleWorld &world) const;
    void unsettle_cut_off(const std::vector<Hold> &held, const RuleWorld &world);
    bool sees(kinetra::Vec2 from, kinetra::Vec2 to, const RuleWorld &world) const;
    bool send_on(float dt, const RuleWorld &world);
    bool let_in(float dt, const RuleWorld &world);
    std::optional<std::size_t> longest_waiting(double ticks_per_second, const std::vector<bool> &full) const;
    std::optional<kinetra::Vec2> free_place(std::size_t rule, const RuleWorld &world) const;
    void enter(std::size_t rule, kinetra::Vec2 place, const RuleWorld &world);
    kinetra::Vec2 position_of(const Traveller &traveller, const RuleWorld &world) const;
    kinetra::Vec2 last_stop(const Traveller &traveller) const;
    bool beside(kinetra::Vec2 position, kinetra::Vec2 stop, const Traveller &settled,
                const RuleWorld &world) const;
    bool beside_settled(kinetra::Vec2 position, kinetra::Vec2 stop, const RuleWorld &world) const;
};
}
