#include "evo/school/curricula.h"

#include <kinetra/simulation/random.h>

#include <random>
#include <string>
#include <utility>

namespace evo::school {
namespace {
/// The labs, as their cell streams tell them apart.
enum class Lab : std::uint32_t { demo, dotio, i4sim };

/// The stream that draws the cells of the subject at `place` of `lab` for the run's `seed`:
/// apart from the pupil's stream, which is seeded with `seed` alone.
std::mt19937 cell_stream(Lab lab, std::uint32_t seed, std::size_t place) {
    std::seed_seq sequence{static_cast<std::uint32_t>(lab), seed, static_cast<std::uint32_t>(place)};
    return std::mt19937(sequence);
}

/// A factor of variation_factors, from one draw.
float factor(std::mt19937 &stream) {
    return variation_factors[static_cast<std::size_t>(
        kinetra::uniform_index(stream, static_cast<int>(variation_factors.size())))];
}

/// The lessons of `cells` one after another, each watched by `watch`.
template <typename Cell, typename Watch> Lessons pooled(const std::vector<Cell> &cells, Watch watch) {
    Lessons lessons;
    for (const auto &cell : cells) {
        const auto watched = watch(cell);
        lessons.insert(lessons.end(), watched.begin(), watched.end());
    }
    return lessons;
}
} // namespace

std::vector<DemoCourse> demo_cells(std::string_view scenario, std::size_t place, std::uint32_t seed) {
    std::vector<DemoCourse> cells{{std::string(scenario), seed, demo_seconds}};
    auto stream = cell_stream(Lab::demo, seed, place);
    while (cells.size() < cells_per_subject) {
        DemoCourse cell{std::string(scenario), static_cast<std::uint32_t>(stream()), demo_seconds};
        cell.speed = factor(stream);
        cell.separation = factor(stream);
        cell.horizon = factor(stream);
        // Drawn for every scenario, so the draws do not depend on which it is.
        const auto agents = terrain_agents[static_cast<std::size_t>(
            kinetra::uniform_index(stream, static_cast<int>(terrain_agents.size())))];
        if (scenario == "terrain")
            cell.agents = agents;
        cells.push_back(cell);
    }
    return cells;
}

std::vector<DotioCourse> dotio_cells(DotioDifficulty difficulty, std::uint32_t seed) {
    std::vector<DotioCourse> cells{{seed, dotio_seconds, difficulty}};
    auto stream = cell_stream(Lab::dotio, seed, static_cast<std::size_t>(difficulty));
    while (cells.size() < cells_per_subject) {
        DotioCourse cell{static_cast<std::uint32_t>(stream()), dotio_seconds, difficulty};
        cell.speed = factor(stream);
        cell.enemies = factor(stream);
        cells.push_back(cell);
    }
    return cells;
}

std::vector<I4simCourse> i4sim_cells(std::string_view blueprint, std::size_t place, std::uint32_t seed) {
    std::vector<I4simCourse> cells{{std::string(blueprint), seed, i4sim_seconds}};
    auto stream = cell_stream(Lab::i4sim, seed, place);
    while (cells.size() < cells_per_subject) {
        I4simCourse cell{std::string(blueprint), static_cast<std::uint32_t>(stream()), i4sim_seconds};
        cell.speed = factor(stream);
        cells.push_back(cell);
    }
    return cells;
}

Curriculum demo_curriculum(std::uint32_t seed, SenseRange range) {
    Curriculum curriculum;
    std::size_t place = 0;
    for (const auto name : demo_scenarios())
        curriculum.push_back(
            {std::string(name), pooled(demo_cells(name, place++, seed),
                                       [&](const DemoCourse &cell) { return watch_demo(cell, range); })});
    return curriculum;
}

Curriculum dotio_curriculum(std::uint32_t seed, SenseRange range) {
    constexpr std::array<std::pair<const char *, DotioDifficulty>, 3> difficulties{
        {{"easy", DotioDifficulty::easy},
         {"medium", DotioDifficulty::medium},
         {"hard", DotioDifficulty::hard}}};
    Curriculum curriculum;
    for (const auto &[name, difficulty] : difficulties)
        curriculum.push_back({name, pooled(dotio_cells(difficulty, seed), [&](const DotioCourse &cell) {
                                  return watch_dotio(cell, range);
                              })});
    return curriculum;
}

Curriculum i4sim_curriculum(std::uint32_t seed, SenseRange range) {
    Curriculum curriculum;
    std::size_t place = 0;
    for (const auto blueprints : {i4sim_showcases(), i4sim_floors()})
        for (const auto blueprint : blueprints)
            curriculum.push_back({std::string(blueprint),
                                  pooled(i4sim_cells(blueprint, place++, seed),
                                         [&](const I4simCourse &cell) { return watch_i4sim(cell, range); })});
    return curriculum;
}

} // namespace evo::school
