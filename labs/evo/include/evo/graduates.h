#pragma once
#include "evo/brain.h"
#include "evo/world.h"

#include <array>
#include <cstdint>
#include <istream>
#include <optional>
#include <ostream>
#include <span>
#include <vector>

namespace evo {

struct Course {
    Habitat habitat{Habitat::maze};
    std::uint64_t class_seconds{900};
    std::uint64_t duel_seconds{600}, forage_seconds{60};
};

inline constexpr std::array<std::uint32_t, 3> exam_seeds{101, 102, 103};
inline constexpr std::uint32_t exam_duels = 2 * static_cast<std::uint32_t>(exam_seeds.size());

struct Graduate {
    std::uint32_t seed{};
    std::uint8_t tribe{};
    std::uint32_t generation{}, children{};
    Brain brain;
    std::uint32_t won{}, level{}, lost{};
    std::uint64_t eaten{}, pupil_eaten{};
};

std::optional<Graduate> graduate_of(const World &world, std::uint32_t seed);

void examine(Graduate &graduate, const Brain &pupil, const Course &course);

std::optional<Graduate> hold_class(const Course &course, std::uint32_t seed,
                                   std::span<const Founder> founders);

struct SchoolRecord {
    Course course;
    std::vector<Graduate> graduates;
};

void write(std::ostream &out, const SchoolRecord &record);
SchoolRecord read_school(std::istream &in);

const std::vector<SchoolRecord> &stored_schools();
const SchoolRecord &stored_school(Habitat habitat);

inline constexpr std::uint32_t open_world_seed = 4;

std::vector<Founder> graduate_founders(std::span<const SchoolRecord> schools);

struct ExamTotals {
    std::uint64_t won{}, level{}, lost{};
    std::uint64_t eaten{}, pupil_eaten{};
    std::uint64_t duels() const { return won + level + lost; }
};
ExamTotals exam_totals(const SchoolRecord &record);

}
