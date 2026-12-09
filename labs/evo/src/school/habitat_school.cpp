#include "evo/school/habitat_school.h"

#include <stdexcept>

namespace evo::school {

SchoolRecord hold_school(const Course &course, std::uint32_t first_seed, int classes, Schools schools,
                         const ClassHeld &held, const Watching &watching) {
    if (classes < 1)
        throw std::invalid_argument("A school needs at least one class");
    SchoolRecord record{course, {}};
    for (int index = 0; index < classes; ++index) {
        const auto seed = first_seed + static_cast<std::uint32_t>(index);
        const auto founders = grazer_founders(seed, schools, {}, BrainKind::reflex, watching);
        const auto graduate = hold_class(course, seed, founders);
        if (graduate)
            record.graduates.push_back(*graduate);
        if (held)
            held(seed, graduate);
    }
    return record;
}

} // namespace evo::school
