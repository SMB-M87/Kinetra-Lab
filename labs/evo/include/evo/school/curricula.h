#pragma once

#include "evo/lessons.h"
#include "evo/school/boids_teacher.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"
#include "evo/senses.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace evo::school {

inline constexpr std::size_t default_cells = 1;
inline constexpr std::size_t most_cells = 8;
inline constexpr float encounter_weight = 0.5f;

struct Watching {
    std::size_t cells{default_cells};
    bool encounters{};
    bool boids{};
};

inline constexpr std::array<float, 3> variation_factors{0.75f, 1.f, 1.25f};
inline constexpr std::array<int, 3> terrain_agents{0, 24, 48};

inline constexpr double demo_seconds = 30, dotio_seconds = 120, i4sim_seconds = 20;

constexpr double cell_seconds(double seconds, std::size_t cells) {
    return cells == 1 ? seconds : seconds / 2;
}

inline constexpr std::string_view h_crossing_scene = "showcase/h-crossing.json";
inline constexpr double h_crossing_cell_seconds = 12;

constexpr double i4sim_cell_seconds(std::string_view blueprint, std::size_t cells) {
    return cells > 1 && blueprint == h_crossing_scene ? h_crossing_cell_seconds
                                                      : cell_seconds(i4sim_seconds, cells);
}

std::vector<DemoCourse> demo_cells(std::string_view scenario, std::size_t place, std::uint32_t seed,
                                   std::size_t cells);
std::vector<DotioCourse> dotio_cells(DotioDifficulty difficulty, std::uint32_t seed, std::size_t cells);
std::vector<I4simCourse> i4sim_cells(std::string_view blueprint, std::size_t place, std::uint32_t seed,
                                     std::size_t cells);

Curriculum demo_curriculum(std::uint32_t seed, const Watching &watching = {}, SenseRange range = {});

Curriculum dotio_curriculum(std::uint32_t seed, const Watching &watching = {}, SenseRange range = {});

Curriculum i4sim_curriculum(std::uint32_t seed, const Watching &watching = {}, SenseRange range = {});

}
