#include "evo/lessons.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace evo {
namespace {
/// Refuses a Schooling whose attention weight is negative or not finite.
void check(const Schooling &schooling) {
    if (!(schooling.attention_weight >= 0) || !std::isfinite(schooling.attention_weight))
        throw std::invalid_argument("A school's attention weight must be finite and not negative");
}

/// One step of Brain::learn on `lesson` as a school takes it.
void learn(Brain &brain, const Lesson &lesson, const Schooling &schooling) {
    // Without a weight no target is passed at all, so the step is the one before #633's.
    const Brain::AttentionTarget attend{lesson.encounter.value_or(0), schooling.attention_weight};
    brain.learn(lesson.senses, lesson.action, schooling.rate, {}, {}, lesson.objects, Brain::Teaching::school,
                schooling.attention_weight > 0 && lesson.encounter ? &attend : nullptr);
}
} // namespace

float mean_error(const Brain &brain, std::span<const Lesson> lessons) {
    if (lessons.empty())
        return 0;
    // In double: a float sum over ten thousands of lessons would drop the small errors.
    double sum = 0;
    for (const auto &lesson : lessons) {
        const auto action = brain.think(lesson.senses, {}, {}, lesson.objects).action;
        const double forward = action.forward - lesson.action.forward,
                     left = action.left - lesson.action.left;
        sum += forward * forward + left * left;
    }
    return static_cast<float>(sum / static_cast<double>(lessons.size()));
}

SchoolReport teach(Brain &brain, std::span<const Lesson> lessons, const Schooling &schooling,
                   std::mt19937 &random) {
    check(schooling);
    SchoolReport report;
    report.before = report.after = mean_error(brain, lessons);
    if (lessons.empty())
        return report;
    for (std::size_t step = 0; step < schooling.steps; ++step) {
        const auto &lesson = lessons[static_cast<std::size_t>(
            kinetra::uniform_index(random, static_cast<int>(lessons.size())))];
        learn(brain, lesson, schooling);
    }
    report.after = mean_error(brain, lessons);
    return report;
}

namespace {
/// The weight `subject` is drawn with: zero without lessons.
float drawn_weight(const Subject &subject) {
    if (!(subject.weight >= 0) || !std::isfinite(subject.weight))
        throw std::invalid_argument("A subject's weight must be finite and not negative");
    return subject.lessons.empty() ? 0.f : subject.weight;
}
} // namespace

float mean_error(const Brain &brain, const Curriculum &curriculum) {
    double sum = 0, weights = 0;
    for (const auto &subject : curriculum) {
        const double weight = drawn_weight(subject);
        if (weight > 0) {
            sum += weight * mean_error(brain, subject.lessons);
            weights += weight;
        }
    }
    return weights > 0 ? static_cast<float>(sum / weights) : 0.f;
}

SchoolReport teach(Brain &brain, const Curriculum &curriculum, const Schooling &schooling,
                   std::mt19937 &random) {
    check(schooling);
    SchoolReport report;
    report.before = report.after = mean_error(brain, curriculum);
    // Cumulative weights, so that one uniform draw picks a subject.
    std::vector<double> bounds;
    double total = 0;
    std::size_t last = 0;
    for (const auto &subject : curriculum) {
        const float weight = drawn_weight(subject);
        if (weight > 0)
            last = bounds.size();
        total += weight;
        bounds.push_back(total);
    }
    if (!(total > 0))
        return report;
    for (std::size_t step = 0; step < schooling.steps; ++step) {
        const double drawn = static_cast<double>(kinetra::uniform_unit(random)) * total;
        // The first subject whose bound lies above the draw, which skips those of weight zero;
        // a product that rounds up to the total falls to the last subject that is drawn.
        const auto place = std::min(
            last, static_cast<std::size_t>(std::ranges::upper_bound(bounds, drawn) - bounds.begin()));
        const auto &lessons = curriculum[place].lessons;
        const auto &lesson = lessons[static_cast<std::size_t>(
            kinetra::uniform_index(random, static_cast<int>(lessons.size())))];
        learn(brain, lesson, schooling);
    }
    report.after = mean_error(brain, curriculum);
    return report;
}

std::size_t lesson_count(const Curriculum &curriculum) {
    std::size_t count = 0;
    for (const auto &subject : curriculum)
        count += subject.lessons.size();
    return count;
}

} // namespace evo
