#pragma once

#include "evo/brain.h"

#include <cstddef>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace evo {

struct Lesson {
    Senses senses{};
    Action action;
    Objects objects{};
    std::optional<std::size_t> encounter{};
};

using Lessons = std::vector<Lesson>;

struct Subject {
    std::string name;
    Lessons lessons;
    float weight{1};
};

using Curriculum = std::vector<Subject>;

struct Schooling {
    std::size_t steps{60000};
    float rate{0.05f};
    float initial_scale{0.3f};
    float attention_weight{0};
};

struct SchoolReport {
    float before{}, after{};
};

float mean_error(const Brain &brain, std::span<const Lesson> lessons);

float mean_error(const Brain &brain, const Curriculum &curriculum);

SchoolReport teach(Brain &brain, std::span<const Lesson> lessons, const Schooling &schooling,
                   std::mt19937 &random);

SchoolReport teach(Brain &brain, const Curriculum &curriculum, const Schooling &schooling,
                   std::mt19937 &random);

std::size_t lesson_count(const Curriculum &curriculum);

}
