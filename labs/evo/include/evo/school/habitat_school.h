#pragma once

#include "evo/graduates.h"
#include "evo/school/founders.h"

#include <cstdint>
#include <functional>

namespace evo::school {

inline constexpr int default_classes = 8;

using ClassHeld = std::function<void(std::uint32_t seed, const std::optional<Graduate> &graduate)>;

SchoolRecord hold_school(const Course &course, std::uint32_t first_seed = 1, int classes = default_classes,
                         Schools schools = Schools::all, const ClassHeld &held = {},
                         const Watching &watching = {});

}
