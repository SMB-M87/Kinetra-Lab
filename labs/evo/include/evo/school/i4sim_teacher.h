#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace evo::school {

inline constexpr std::uint8_t i4sim_tribe = 2;

enum class I4simShowcase { junction_crossing, corridor_passing, predictive_passing, h_crossing };

struct I4simCourse {
    std::string blueprint{"showcase/junction-crossing.json"};
    std::uint32_t seed{1};
    double seconds{20};
    double speed{1};
    bool encounters{};
};

Lessons watch_i4sim(const I4simCourse &course, SenseRange range = {});

std::span<const std::string_view> i4sim_showcases();
std::span<const std::string_view> i4sim_floors();

Lessons watch_i4sim(I4simShowcase showcase, std::uint32_t seed, unsigned seconds, SenseRange range = {});

}
