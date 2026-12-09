#include "evo/school/founders.h"

#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"

#include <random>

namespace evo::school {
namespace {
/// A random brain of `kind` from `random`, taught `lessons`; tells `graduated` what the school
/// did.
Brain pupil(std::mt19937 &random, const Lessons &lessons, std::string_view school, bool hunter,
            const Graduated &graduated, BrainKind kind) {
    const Schooling schooling;
    auto brain = Brain::random(random, schooling.initial_scale, kind);
    const auto report = teach(brain, lessons, schooling, random);
    if (graduated)
        graduated({school, hunter, lessons.size(), report});
    return brain;
}
} // namespace

std::vector<Founder> grazer_founders(std::uint32_t seed, Schools schools, const Graduated &graduated,
                                     BrainKind kind) {
    std::mt19937 random(seed);
    std::vector<Founder> founders;
    if (schools == Schools::demo || schools == Schools::all)
        founders.push_back(
            {pupil(random, watch_demo_showcases(seed), "Demo", false, graduated, kind), demo_tribe});
    if (schools == Schools::dotio || schools == Schools::all)
        founders.push_back(
            {pupil(random, watch_dotio({seed, dotio_seconds}), "Dotio", false, graduated, kind),
             dotio_tribe});
    if (schools == Schools::i4sim || schools == Schools::all)
        founders.push_back(
            {pupil(random, watch_i4sim_showcases(seed), "i4sim", false, graduated, kind), i4sim_tribe});
    if (founders.empty())
        founders.push_back({Brain::random(random, Schooling{}.initial_scale), 0});
    return founders;
}

Founder hunter_founder(std::uint32_t seed, HunterSchool school, const Graduated &graduated, BrainKind kind) {
    // A stream of its own, so adding hunters changes no grazer founder.
    std::mt19937 random(seed + 1);
    switch (school) {
    case HunterSchool::demo:
        return {pupil(random, watch_demo_showcases(seed), "Demo", true, graduated, kind), demo_tribe,
                Role::hunter};
    case HunterSchool::dotio:
        return {pupil(random, watch_dotio({seed, dotio_seconds}), "Dotio", true, graduated, kind),
                dotio_tribe, Role::hunter};
    case HunterSchool::i4sim:
        return {pupil(random, watch_i4sim_showcases(seed), "i4sim", true, graduated, kind), i4sim_tribe,
                Role::hunter};
    case HunterSchool::random:
        break;
    }
    return {Brain::random(random, Schooling{}.initial_scale), 0, Role::hunter};
}

std::vector<Founder> founders(std::uint32_t seed, Schools schools, std::optional<HunterSchool> hunters,
                              const Graduated &graduated, BrainKind kind) {
    auto result = grazer_founders(seed, schools, graduated, kind);
    if (hunters)
        result.push_back(hunter_founder(seed, *hunters, graduated, kind));
    return result;
}

} // namespace evo::school
