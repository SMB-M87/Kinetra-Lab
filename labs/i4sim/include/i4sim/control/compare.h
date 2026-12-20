#pragma once
#include "i4sim/control/blueprint_session.h"
#include "i4sim/simulation/model.h"
#include "i4sim/simulation/simulation.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace i4sim {

enum class CompareChoice {
    guarantee,
    steering,
    junction_traffic,
    corridor_traffic,
    predictive_passing,
    make_way,
    safety_stop,
};

inline constexpr std::array compare_choices{
    CompareChoice::guarantee,        CompareChoice::steering,           CompareChoice::junction_traffic,
    CompareChoice::corridor_traffic, CompareChoice::predictive_passing, CompareChoice::make_way,
    CompareChoice::safety_stop};

MotionSettings compared(MotionSettings settings, CompareChoice choice);
std::string_view compare_name(CompareChoice choice);
std::string_view compare_value(CompareChoice choice, const MotionSettings &settings);
std::vector<CompareChoice> compare_differences(const MotionSettings &a, const MotionSettings &b);

class ComparedRun {
  public:
    ComparedRun(const BlueprintSession &leader, CompareChoice choice);

    void follow(const BlueprintSession &leader);
    void step();
    void mirror(const Simulation &leader);

    CompareChoice choice() const { return choice_; }
    const Simulation &simulation() const { return simulation_; }
    std::uint64_t ticks() const { return simulation_.ticks(); }

  private:
    CompareChoice choice_;
    std::uint64_t generation_;
    std::uint64_t motion_revision_;
    Simulation simulation_;
};
}
