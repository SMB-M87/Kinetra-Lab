#pragma once
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/policy_work.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace i4sim::test {
inline Blueprint edited(EditResult result) {
    return std::get<Edit>(std::move(result)).floor;
}
inline Blueprint draft_of(const Simulation &simulation) {
    return edited(open_floor(simulation.blueprint()));
}
MotionSettings every_switch(MotionSettings motion = {});

struct RandomEdits {
    std::filesystem::path floor;
    std::uint32_t seed{};
    MotionSettings motion;
    std::uint64_t ticks{};
    std::uint64_t longest_pause{};
    bool disturb{};
};
struct RandomOutcome {
    std::size_t changes{}, refused{};
    std::size_t moved{}, removed{}, smaller{}, with_failed{}, with_closed{};
    std::uint64_t steps{}, yields{};
    PolicyWork work;
    std::vector<std::string> faults;
};
RandomOutcome run_random_edits(const RandomEdits &edits);

struct OpenSpells {
    std::set<std::string> open;
    std::vector<std::string> faults;
};
OpenSpells open_spells(std::span<const SimulationEvent> events);

std::vector<std::string> faults_of_change(const Simulation &before, const Simulation &after);
}
