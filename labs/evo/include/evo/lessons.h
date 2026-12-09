#pragma once

#include "evo/brain.h"

#include <cstddef>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace evo {

/// One observed decision of a teacher: what it perceived and what it then did, in the terms
/// of a creature of this lab (evo::senses, Action), and the objects near it that a mind
/// attends to (evo::objects), which a reflex brain ignores.
struct Lesson {
    Senses senses{};
    Action action;
    Objects objects{};
    /// The slot of `objects` that holds the neighbor the teacher's steering answered, as the
    /// lab's debug layer AIDS shows it (its encounter), when a course records it and that
    /// neighbor is among the objects (#633); a mind's school may teach its attention to it
    /// (Schooling::attention_weight).
    std::optional<std::size_t> encounter{};
};

/// The lessons of a school, in the order they were recorded.
using Lessons = std::vector<Lesson>;

/// The lessons of one course of a school, such as one scenario of a lab, and its weight: the
/// share of a school's draws it gets against the other subjects, whatever its number of
/// lessons, so a course with many lessons does not drown the others.
struct Subject {
    /// The course, for a report: the lab's name of its scenario or blueprint.
    std::string name;
    Lessons lessons;
    /// Finite and not negative; a subject of weight zero, or without lessons, is never drawn.
    float weight{1};
};

/// The subjects of a school.
using Curriculum = std::vector<Subject>;

/// How a brain is taught.
struct Schooling {
    /// Lessons a brain is shown in all, each drawn at random from the school's lessons.
    std::size_t steps{60000};
    /// Step of the gradient descent (Brain::learn).
    float rate{0.05f};
    /// Scale of the random weights a pupil starts with.
    float initial_scale{0.3f};
    /// The weight of a lesson's encounter as a second target of a mind's attention
    /// (Brain::AttentionTarget); zero, the default, teaches none, and a lesson without an
    /// encounter none either. Finite and not negative.
    float attention_weight{0};
};

/// What a school did to a brain: its mean squared error over all lessons before and after.
struct SchoolReport {
    float before{}, after{};
};

/// The mean of the squared error of `brain` over `lessons`, summed over both outputs; zero
/// for no lessons.
float mean_error(const Brain &brain, std::span<const Lesson> lessons);

/// The error of `brain` over `curriculum`: the mean_error() of each subject with lessons,
/// weighted by its weight; zero when no subject has lessons and weight. Throws
/// std::invalid_argument for a negative or non-finite weight.
float mean_error(const Brain &brain, const Curriculum &curriculum);

/// Teaches `brain` to imitate `lessons`: `schooling.steps` times one lesson, drawn with one
/// draw of `random`, and one step of Brain::learn; a mind from rest, with its attention taught
/// (Brain::Teaching::school), and with a positive Schooling::attention_weight toward each
/// lesson's encounter. The same brain, lessons and generator state give the same
/// graduate. Changes nothing for no lessons. Throws std::invalid_argument for a negative or
/// non-finite Schooling::attention_weight.
SchoolReport teach(Brain &brain, std::span<const Lesson> lessons, const Schooling &schooling,
                   std::mt19937 &random);

/// Teaches `brain` the subjects of `curriculum` as teach() teaches lessons, but each step
/// first draws a subject by its weight, with one draw of `random`, and then one of its
/// lessons, with another. The report is mean_error() over the curriculum. Changes nothing when
/// no subject has lessons and weight. Throws std::invalid_argument for a negative or
/// non-finite weight, of a subject or Schooling::attention_weight.
SchoolReport teach(Brain &brain, const Curriculum &curriculum, const Schooling &schooling,
                   std::mt19937 &random);

/// The lessons of all subjects of `curriculum` together.
std::size_t lesson_count(const Curriculum &curriculum);

} // namespace evo
