#pragma once

#include "evo/lessons.h"
#include "evo/school/curricula.h"
#include "evo/world.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace evo::school {

enum class Schools { none, demo, dotio, i4sim, all };

enum class HunterSchool { random, demo, dotio, i4sim };

inline constexpr int default_hunters = 8;

struct Graduation {
    std::string_view school;
    bool hunter{};
    std::size_t lessons{};
    SchoolReport report;
};

using Graduated = std::function<void(const Graduation &)>;

std::vector<Founder> grazer_founders(std::uint32_t seed, Schools schools, const Graduated &graduated = {},
                                     BrainKind kind = BrainKind::reflex, const Watching &watching = {});

Founder hunter_founder(std::uint32_t seed, HunterSchool school, const Graduated &graduated = {},
                       BrainKind kind = BrainKind::reflex, const Watching &watching = {});

std::vector<Founder> founders(std::uint32_t seed, Schools schools, std::optional<HunterSchool> hunters,
                              const Graduated &graduated = {}, BrainKind kind = BrainKind::reflex,
                              const Watching &watching = {});

}
