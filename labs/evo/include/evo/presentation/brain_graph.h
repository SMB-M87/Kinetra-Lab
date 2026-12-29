#pragma once

#include "evo/brain.h"
#include "evo/inspection.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>

#include <array>
#include <string_view>

namespace evo {

inline constexpr std::array<std::string_view, output_count> action_labels{"FWD", "LEFT", "CALL"},
    action_cards{"evo.brain.forward", "evo.brain.left", "evo.brain.call"};
inline constexpr std::array<std::string_view, sense_groups.size()> sense_cards{
    "evo.brain.goal",  "evo.brain.speed",   "evo.brain.hunger", "evo.brain.neighbors",
    "evo.brain.rocks", "evo.brain.hunters", "evo.brain.hear"};

inline constexpr float working_signal = 0.12f;
constexpr bool at_work(float value) {
    return value >= working_signal || value <= -working_signal;
}

struct BrainGraph {
    std::array<kinetra::Vec2, sense_groups.size()> inputs{};
    std::array<kinetra::Vec2, hidden_count> hidden{};
    std::array<kinetra::Vec2, output_count> outputs{};
};

void draw_brain_lines(kinetra::Runtime &runtime, const BrainGraph &graph, const BrainAtWork &brain,
                      float scale = 1, float share = 1);

}
