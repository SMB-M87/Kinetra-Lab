#pragma once
// A habitat as a school. A class is a run of the habitat on one seed, founded as every
// habitat is, and its graduate is the grazer that had the most children there. The exam sets
// a graduate against the pupil its line began as, and a school's record keeps the graduates
// with their exams as a text file, so a release carries them and a report can name them.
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

/// How a habitat's school is held. The defaults are the lab's own schools.
struct Course {
    /// The habitat a class lives in, with the default WorldSettings otherwise.
    Habitat habitat{Habitat::maze};
    /// Simulated seconds a class lives before its graduate is taken.
    std::uint64_t class_seconds{900};
    /// Simulated seconds of each duel of the exam, and of each of its foraging trials.
    std::uint64_t duel_seconds{600}, forage_seconds{60};
};

/// Seeds of an exam: each has a duel both ways round, and a foraging trial for the graduate
/// and one for its pupil.
inline constexpr std::array<std::uint32_t, 3> exam_seeds{101, 102, 103};
/// Duels of one exam.
inline constexpr std::uint32_t exam_duels = 2 * static_cast<std::uint32_t>(exam_seeds.size());

/// A graduate of a habitat's school, and how it did in its exam.
struct Graduate {
    /// Seed of its class.
    std::uint32_t seed{};
    /// The tribe its line carried in the class: that of the founder it descends from, such as
    /// the lab's school that founder went to.
    std::uint8_t tribe{};
    /// Births between that founder and the graduate, and the children it had in its class.
    std::uint32_t generation{}, children{};
    /// Its brain as its creature code holds it (evo/code.h), which is what the exam examined
    /// and what a record keeps.
    Brain brain;
    /// The exam's duels against its pupil that it won, that ended level and that it lost;
    /// together exam_duels once examined.
    std::uint32_t won{}, level{}, lost{};
    /// Pieces of food its copies ate in the exam's foraging trials, and its pupil's copies in
    /// the same trials.
    std::uint64_t eaten{}, pupil_eaten{};
};

/// The graduate of the class `world` is, for the class of `seed`: its living grazer with the
/// most children, the oldest of equals, not yet examined. Nothing when no grazer lives.
std::optional<Graduate> graduate_of(const World &world, std::uint32_t seed);

/// Examines `graduate` against `pupil`, the brain its line began as, both as their codes hold
/// them: on each of exam_seeds a duel both ways round in `course.habitat` for
/// `course.duel_seconds`, and a foraging trial for each of the two (evo/trials.h). Fills the
/// graduate's `won`, `level`, `lost`, `eaten` and `pupil_eaten`.
void examine(Graduate &graduate, const Brain &pupil, const Course &course);

/// Holds the class of `seed`: a world of `course.habitat` on that seed, founded by `founders`
/// as a habitat of the lab is, lives for `course.class_seconds`, and its graduate is examined
/// against the founder whose tribe it carries. Nothing when no grazer lives at the end.
/// Throws as World does for founders it cannot start from.
std::optional<Graduate> hold_class(const Course &course, std::uint32_t seed,
                                   std::span<const Founder> founders);

/// What a habitat's school came to: how it was held, and its graduates in the order of their
/// classes.
struct SchoolRecord {
    Course course;
    std::vector<Graduate> graduates;
};

/// Writes `record` as text: a header with the course, then a line per graduate with its
/// class, its line of descent, its exam and its creature code.
void write(std::ostream &out, const SchoolRecord &record);
/// Reads what write() wrote. Throws std::runtime_error that says what is wrong for anything
/// else: another format or version, an unknown habitat, a missing or malformed line, a number
/// out of range, or a code that evo::decode refuses or that is no grazer's.
SchoolRecord read_school(std::istream &in);

/// The schools of this release: the records of labs/evo/schools, one per habitat in the order
/// of evo::habitats, as they were compiled into the program. They were held with
/// `kinetra_evo --hold-school` under the rules of the release they were stored in. Throws as
/// read_school() does when a stored record is damaged.
const std::vector<SchoolRecord> &stored_schools();
/// The stored school of `habitat`. Throws std::invalid_argument for a habitat without one.
const SchoolRecord &stored_school(Habitat habitat);

/// The seed of the open world of a release. The world is one world: the same for everyone who
/// opens a release, and the same place in every release after it.
inline constexpr std::uint32_t open_world_seed = 4;

/// The founders of a world of graduates: every graduate of `schools` as a grazer's founder
/// whose tribe is the place of its school in `schools`; for stored_schools() that is the
/// place of the school's habitat in evo::habitats. They come class by class, a graduate of
/// each school in turn, so a world, which makes its creatures from its founders in turn,
/// gives every school as many when its creatures are a multiple of the schools. Throws
/// std::invalid_argument for more schools than a tribe can number.
std::vector<Founder> graduate_founders(std::span<const SchoolRecord> schools);

/// What the exams of a school's graduates come to together.
struct ExamTotals {
    std::uint64_t won{}, level{}, lost{};
    std::uint64_t eaten{}, pupil_eaten{};
    /// The duels the graduates took.
    std::uint64_t duels() const { return won + level + lost; }
};
ExamTotals exam_totals(const SchoolRecord &record);

} // namespace evo
