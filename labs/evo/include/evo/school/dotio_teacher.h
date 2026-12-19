#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>

namespace evo::school {

enum class DotioDifficulty { easy, medium, hard };

struct DotioCourse {
    std::uint32_t seed{1};
    double seconds{60};
    DotioDifficulty difficulty{DotioDifficulty::medium};
    float speed{1}, enemies{1};
};

Lessons watch_dotio(const DotioCourse &course, SenseRange range = {});

inline constexpr std::uint8_t demo_tribe = 0, dotio_tribe = 1;

}
