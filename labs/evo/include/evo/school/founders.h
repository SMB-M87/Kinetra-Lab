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

/// Which schools the grazers' founders of a run go to: one of them, all three, or none.
enum class Schools { none, demo, dotio, i4sim, all };

/// The school a run's hunter founder goes to, or `random` for a brain without school.
enum class HunterSchool { random, demo, dotio, i4sim };

/// Hunters a meadow with hunters starts with unless its program says otherwise.
inline constexpr int default_hunters = 8;

/// One pupil's school, for a program that reports it.
struct Graduation {
    /// The lab it watched: "Demo", "Dotio" or "i4sim".
    std::string_view school;
    /// Whether the pupil founds the hunters.
    bool hunter{};
    /// Lessons the school gave.
    std::size_t lessons{};
    /// The pupil's error over them before and after.
    SchoolReport report;
};

/// Called once per pupil, in the order the pupils leave school.
using Graduated = std::function<void(const Graduation &)>;

/// The grazers' founders of a run for `seed`: a pupil per school of `schools`, each the
/// founder of its school's tribe (demo_tribe, dotio_tribe, i4sim_tribe), in that order; for
/// Schools::none one random brain of tribe 0. A pupil is a random brain taught the curriculum
/// of its school (evo/school/curricula.h) with the default Schooling: demo_curriculum(),
/// dotio_curriculum() or i4sim_curriculum(), each with `seed` and as `watching` asks (by
/// default one cell a subject, the labs' own scenes alone, without the matrix and without the
/// labs' debug layers); a pupil of Watching::encounters is taught with encounter_weight as its
/// Schooling::attention_weight. The same seed and schools give
/// the same founders. The schools take seconds in a Release build and a minute or more in a
/// Debug build. Throws as the schools do, for
/// i4sim when its bundled blueprints are not beside the program. A pupil is a brain of `kind`
/// (Brain::random()): a school of minds teaches their attention too, from the teachers' own
/// objects (Lesson::objects); a random founder is a reflex brain, which a world of minds
/// converts.
std::vector<Founder> grazer_founders(std::uint32_t seed, Schools schools, const Graduated &graduated = {},
                                     BrainKind kind = BrainKind::reflex, const Watching &watching = {});

/// The hunters' founder of a run for `seed`: a pupil of `school` in that school's tribe, or
/// for HunterSchool::random a random brain of tribe 0. It draws from a stream of its own, so
/// hunters change no grazer founder of the same seed. Throws as grazer_founders() does.
Founder hunter_founder(std::uint32_t seed, HunterSchool school, const Graduated &graduated = {},
                       BrainKind kind = BrainKind::reflex, const Watching &watching = {});

/// What a meadow of `kinetra_evo` starts from: grazer_founders(), and with `hunters` the
/// hunter_founder() after them.
std::vector<Founder> founders(std::uint32_t seed, Schools schools, std::optional<HunterSchool> hunters,
                              const Graduated &graduated = {}, BrainKind kind = BrainKind::reflex,
                              const Watching &watching = {});

} // namespace evo::school
