#pragma once

#include "evo/carcass.h"
#include "evo/world.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace evo {

using Names = std::unordered_map<std::uint32_t, std::string>;

struct LifeEvent {
    std::uint64_t tick{};
    std::uint32_t id{};
    std::uint8_t tribe{};
    std::string name{};
    std::optional<Cause> death{};
    std::uint32_t children{};
    std::string child{};
};

class BirthsDeaths {
  public:
    static constexpr std::size_t told_limit = 16;

    explicit BirthsDeaths(const World &world);

    void observe(const World &world, const Names &names);
    std::span<const Carcass> bodies(const World &world) const {
        return world.carcasses() ? world.carcasses()->lying() : pictured_.lying();
    }
    static float shown_grown(const Carcass &body) { return body.shown; }
    std::span<const LifeEvent> told() const { return told_; }

  private:
    void bury(const World &world, const Names &names);
    void welcome(const World &world, const Names &names);
    void tell(LifeEvent event);

    Carcasses pictured_;
    std::vector<LifeEvent> told_;
    std::uint32_t last_id_{};
};

const Creature *creature_with(std::span<const Creature> creatures, std::uint32_t id);
float shown_size(const Creature &creature, const WorldSettings &settings);

}
