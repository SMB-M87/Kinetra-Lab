#pragma once

#include "evo/ladder.h"
#include "evo/lineage.h"
#include "evo/world.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace evo {

enum class Goal : std::uint8_t { field, river };
Goal goal_of(const WorldSettings &settings);
bool has_ending(const WorldSettings &settings);

enum class Ending : std::uint8_t { field, river, died_out };

struct RunEnd {
    Ending ending{Ending::died_out};
    std::uint64_t tick{};
    std::uint32_t seed{};
    std::uint32_t generation{};
    std::size_t most_alive{};
    Ladder ladder;
    std::vector<Kin> family;
    bool won() const { return ending != Ending::died_out; }
};

std::optional<RunEnd> run_end(const World &world, const Ladder &climbed, const Lineage &lineage,
                              std::uint64_t began);

std::string run_time(std::uint64_t ticks, float tick_seconds);

}
