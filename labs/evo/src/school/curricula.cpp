#include "evo/school/curricula.h"

#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"

#include <array>
#include <string>
#include <utility>

namespace evo::school {

Curriculum demo_curriculum(std::uint32_t seed, SenseRange range) {
    Curriculum curriculum;
    for (const auto name : demo_scenarios())
        curriculum.push_back({std::string(name), watch_demo({std::string(name), seed, demo_seconds}, range)});
    return curriculum;
}

Curriculum dotio_curriculum(std::uint32_t seed, SenseRange range) {
    constexpr std::array<std::pair<const char *, DotioDifficulty>, 3> difficulties{
        {{"easy", DotioDifficulty::easy},
         {"medium", DotioDifficulty::medium},
         {"hard", DotioDifficulty::hard}}};
    Curriculum curriculum;
    for (const auto &[name, difficulty] : difficulties)
        curriculum.push_back({name, watch_dotio({seed, dotio_seconds, difficulty}, range)});
    return curriculum;
}

Curriculum i4sim_curriculum(std::uint32_t seed, SenseRange range) {
    Curriculum curriculum;
    for (const auto blueprints : {i4sim_showcases(), i4sim_floors()})
        for (const auto blueprint : blueprints)
            curriculum.push_back(
                {std::string(blueprint), watch_i4sim({std::string(blueprint), seed, i4sim_seconds}, range)});
    return curriculum;
}

} // namespace evo::school
