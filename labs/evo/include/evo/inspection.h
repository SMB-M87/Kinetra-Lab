#pragma once

#include "evo/brain.h"
#include "evo/world.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace evo {

struct SenseGroup {
    std::size_t first, count;
};
inline constexpr std::array<SenseGroup, 7> sense_groups{{
    {senses::attractor_forward, 3},
    {senses::speed, 1},
    {senses::hunger, 1},
    {senses::neighbors, senses::sectors},
    {senses::obstacles, senses::sectors},
    {senses::hunters, senses::sectors},
    {senses::heard_forward, 3},
}};
static_assert(sense_groups.back().first + sense_groups.back().count == senses::count,
              "the sense groups cover every sense");

std::string goal_words(const World &world, const Creature &creature);

struct SenseBar {
    std::string label;
    float share{};
};
inline constexpr std::size_t food_bar = 0, rocks_bar = 1, hunters_bar = 2, heard_bar = 3, sense_bar_count = 4;
std::array<SenseBar, sense_bar_count> sense_bars(const World &world, const Creature &creature,
                                                 const Senses &felt);

struct BrainState {
    bool mind{};
    Objects objects{};
    Senses felt{};
    Brain::Thought thought{};
};
BrainState brain_state(const World &world, const Creature &creature);

struct BrainAtWork {
    std::array<float, sense_groups.size()> inputs{};
    std::array<float, hidden_count> hidden{};
    std::array<float, output_count> outputs{};
    std::array<std::array<float, hidden_count>, sense_groups.size()> weights_in{}, work_in{};
    std::array<std::array<float, output_count>, hidden_count> weights_out{}, work_out{};
};
BrainAtWork brain_at_work(std::span<const float> genome, const Senses &felt,
                          const std::array<float, hidden_count> &hidden, const Action &action);
BrainAtWork brain_now(const Creature &creature);

struct NearCall {
    std::uint32_t caller{};
    float loud{};
};
struct CreatureDetails {
    float energy{}, lived{}, seconds{};
    std::optional<NearCall> heard{};
};
CreatureDetails creature_details(const World &world, const Creature &creature);

}
