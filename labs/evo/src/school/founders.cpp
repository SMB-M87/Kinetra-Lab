#include "evo/school/founders.h"

#include "evo/school/curricula.h"
#include "evo/school/demo_teacher.h"
#include "evo/school/dotio_teacher.h"
#include "evo/school/i4sim_teacher.h"

#include <random>

namespace evo::school {
namespace {
/// A random brain of `kind` from `random`, taught `curriculum`; tells `graduated` what the
/// school did.
Brain pupil(std::mt19937 &random, const Curriculum &curriculum, std::string_view school, bool hunter,
            const Graduated &graduated, BrainKind kind, const Watching &watching) {
    Schooling schooling;
    if (watching.encounters)
        schooling.attention_weight = encounter_weight;
    auto brain = Brain::random(random, schooling.initial_scale, kind);
    const auto report = teach(brain, curriculum, schooling, random);
    if (graduated)
        graduated({school, hunter, lesson_count(curriculum), report});
    return brain;
}
} // namespace

std::vector<Founder> grazer_founders(std::uint32_t seed, Schools schools, const Graduated &graduated,
                                     BrainKind kind, const Watching &watching) {
    std::mt19937 random(seed);
    std::vector<Founder> founders;
    if (schools == Schools::demo || schools == Schools::all)
        founders.push_back(
            {pupil(random, demo_curriculum(seed, watching), "Demo", false, graduated, kind, watching),
             demo_tribe});
    if (schools == Schools::dotio || schools == Schools::all)
        founders.push_back(
            {pupil(random, dotio_curriculum(seed, watching), "Dotio", false, graduated, kind, watching),
             dotio_tribe});
    if (schools == Schools::i4sim || schools == Schools::all)
        founders.push_back(
            {pupil(random, i4sim_curriculum(seed, watching), "i4sim", false, graduated, kind, watching),
             i4sim_tribe});
    if (founders.empty())
        founders.push_back({Brain::random(random, Schooling{}.initial_scale), 0});
    return founders;
}

Founder hunter_founder(std::uint32_t seed, HunterSchool school, const Graduated &graduated, BrainKind kind,
                       const Watching &watching) {
    // A stream of its own, so adding hunters changes no grazer founder.
    std::mt19937 random(seed + 1);
    switch (school) {
    case HunterSchool::demo:
        return {pupil(random, demo_curriculum(seed, watching), "Demo", true, graduated, kind, watching),
                demo_tribe, Role::hunter};
    case HunterSchool::dotio:
        return {pupil(random, dotio_curriculum(seed, watching), "Dotio", true, graduated, kind, watching),
                dotio_tribe, Role::hunter};
    case HunterSchool::i4sim:
        return {pupil(random, i4sim_curriculum(seed, watching), "i4sim", true, graduated, kind, watching),
                i4sim_tribe, Role::hunter};
    case HunterSchool::random:
        break;
    }
    return {Brain::random(random, Schooling{}.initial_scale), 0, Role::hunter};
}

std::vector<Founder> founders(std::uint32_t seed, Schools schools, std::optional<HunterSchool> hunters,
                              const Graduated &graduated, BrainKind kind, const Watching &watching) {
    auto result = grazer_founders(seed, schools, graduated, kind, watching);
    if (hunters)
        result.push_back(hunter_founder(seed, *hunters, graduated, kind, watching));
    return result;
}

} // namespace evo::school
