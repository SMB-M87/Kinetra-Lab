#pragma once

#include "evo/graduates.h"
#include "evo/school/founders.h"

#include <cstdint>
#include <functional>

namespace evo::school {

/// Classes of a habitat's school unless its program says otherwise, on seeds 1 to 8: the
/// seeds the lab's measurements use.
inline constexpr int default_classes = 8;

/// Called after each class with its seed and its graduate, examined, or nothing when the
/// class ended without a living grazer.
using ClassHeld = std::function<void(std::uint32_t seed, const std::optional<Graduate> &graduate)>;

/// Holds the school of `course.habitat`: a class (evo::hold_class) for each of `classes`
/// seeds from `first_seed` on, each founded by the pupils of the labs' schools of its own
/// seed (grazer_founders with `schools`), so every class starts where a habitat of that seed
/// starts; its pupils watch the labs as `watching` asks (grazer_founders()). The record holds the graduates
/// in the order of their classes; a class without one is left out. The same course, seeds and schools give
/// the same record. Takes a few seconds a class in a Release build. Throws std::invalid_argument for fewer
/// than one class, and as grazer_founders() does.
SchoolRecord hold_school(const Course &course, std::uint32_t first_seed = 1, int classes = default_classes,
                         Schools schools = Schools::all, const ClassHeld &held = {},
                         const Watching &watching = {});

} // namespace evo::school
