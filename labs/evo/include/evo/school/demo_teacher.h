#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace evo::school {

struct DemoCourse {
    std::string scenario{"crossing"};
    std::uint32_t seed{1};
    double seconds{30};
    float speed{1}, separation{1}, horizon{1};
    int agents{0};
    bool encounters{};
};

std::span<const std::string_view> demo_scenarios();

Lessons watch_demo(const DemoCourse &course, SenseRange range = {});

}
