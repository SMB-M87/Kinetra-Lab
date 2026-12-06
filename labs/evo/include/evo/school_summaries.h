#pragma once

#include <string>
#include <vector>

namespace evo {

/// What one of Evo's schools taught and what came of it, as the launcher's SCHOOLS page shows
/// it beside its list.
struct SchoolSummary {
    /// The row's label, such as "LAB: DEMO" or "HABITAT: MAZE".
    std::string name;
    /// The report: what was learned there, its measurement, and the tribe that came from it,
    /// in paragraphs of a few short sentences.
    std::string text;
};

/// The reports of Evo's schools: the three labs' schools, which a habitat's founders go to, and
/// then the four habitats' schools of the release, whose graduates found the open world. The
/// labs' reports carry the measurements of findings.md; the habitats' are counted from the
/// stored schools (stored_schools()), so they follow the records.
std::vector<SchoolSummary> school_summaries();

} // namespace evo
