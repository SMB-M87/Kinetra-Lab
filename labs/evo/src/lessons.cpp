#include "evo/lessons.h"

#include <kinetra/simulation/random.h>

namespace evo {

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
    SchoolReport report;
    report.before = report.after = mean_error(brain, lessons);
    if (lessons.empty())
        return report;
    for (std::size_t step = 0; step < schooling.steps; ++step) {
        const auto &lesson = lessons[static_cast<std::size_t>(
            kinetra::uniform_index(random, static_cast<int>(lessons.size())))];
        brain.learn(lesson.senses, lesson.action, schooling.rate, {}, {}, lesson.objects,
                    Brain::Teaching::school);
    }
    report.after = mean_error(brain, lessons);
    return report;
}

} // namespace evo
