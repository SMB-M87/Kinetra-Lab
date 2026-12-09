#pragma once

#include "evo/brain.h"

#include <cstddef>
#include <random>
#include <span>
#include <vector>

namespace evo {

/// One observed decision of a teacher: what it perceived and what it then did, in the terms
/// of a creature of this lab (evo::senses, Action), and the objects near it that a mind
/// attends to (evo::objects), which a reflex brain ignores.
struct Lesson {
    Senses senses{};
    Action action;
    Objects objects{};
};

/// The lessons of a school, in the order they were recorded.
using Lessons = std::vector<Lesson>;

/// How a brain is taught.
struct Schooling {
    /// Lessons a brain is shown in all, each drawn at random from the school's lessons.
    std::size_t steps{60000};
    /// Step of the gradient descent (Brain::learn).
    float rate{0.05f};
    /// Scale of the random weights a pupil starts with.
    float initial_scale{0.3f};
};

/// What a school did to a brain: its mean squared error over all lessons before and after.
struct SchoolReport {
    float before{}, after{};
};

/// The mean of the squared error of `brain` over `lessons`, summed over both outputs; zero
/// for no lessons.
float mean_error(const Brain &brain, std::span<const Lesson> lessons);

/// Teaches `brain` to imitate `lessons`: `schooling.steps` times one lesson, drawn with one
/// draw of `random`, and one step of Brain::learn; a mind from rest, with its attention taught
/// (Brain::Teaching::school). The same brain, lessons and generator state give the same
/// graduate. Changes nothing for no lessons.
SchoolReport teach(Brain &brain, std::span<const Lesson> lessons, const Schooling &schooling,
                   std::mt19937 &random);

} // namespace evo
