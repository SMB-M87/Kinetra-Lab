#include "evo/school_summaries.h"
#include "evo/graduates.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace evo {
namespace {
/// `value` with a comma between thousands, as the findings write counts.
std::string counted(std::uint64_t value) {
    auto digits = std::to_string(value);
    for (auto at = digits.size(); at > 3; at -= 3)
        digits.insert(at - 3, ",");
    return digits;
}

/// The tribe a school's creatures carry, by its number and its color in the presentation.
std::string tribe(std::size_t number) {
    static constexpr std::array<std::string_view, 4> colors{"orange", "sky blue", "green", "yellow"};
    return "tribe " + std::to_string(number) + ", " + std::string(colors[number]);
}

/// What a habitat's school is called in a sentence and on its row.
struct HabitatNames {
    std::string_view in_text, row;
};
constexpr std::array<HabitatNames, habitats.size()> habitat_names{
    {{"the meadow", "MEADOW"}, {"the maze", "MAZE"}, {"the rift", "RIFT"}, {"the open world", "OPEN WORLD"}}};

SchoolSummary habitat_summary(std::size_t place) {
    const auto &record = stored_schools()[place];
    const auto totals = exam_totals(record);
    const auto [lowest, highest] = std::ranges::minmax(record.graduates, {}, &Graduate::generation);
    const auto [first, last] = std::ranges::minmax(record.graduates, {}, &Graduate::seed);
    const auto &names = habitat_names[place];
    std::string text = "The school of " + std::string(names.in_text) +
                       " has no teacher: " + std::to_string(record.graduates.size()) +
                       " runs of it, on the seeds " + std::to_string(first.seed) + " to " +
                       std::to_string(last.seed) + ", of " +
                       std::to_string(record.course.class_seconds / 60) +
                       " simulated minutes each, founded by the labs' pupils. Of each run the "
                       "creature with the most children graduates.\n\n";
    text += "Exam: they won " + std::to_string(totals.won) + " of " + std::to_string(totals.duels()) +
            " duels against the pupils they began as, and ate " + counted(totals.eaten) +
            " pieces of food to their pupils' " + counted(totals.pupil_eaten) + ". Generation " +
            std::to_string(lowest.generation) + " to " + std::to_string(highest.generation) + ".\n\n";
    text += "In the open world they are " + tribe(place) + ".";
    return {"HABITAT: " + std::string(names.row), std::move(text)};
}
} // namespace

std::vector<SchoolSummary> school_summaries() {
    // The labs' measurements are those of findings.md#school: thirty copies of a pupil forage
    // for a minute, among 420 pieces of food.
    std::vector<SchoolSummary> reports{
        {"LAB: DEMO",
         "A pupil copies Demo's steering agents in five showcases: it heads for a waypoint, past the "
         "others and around rocks. In a habitat, food takes the waypoint's place.\n\n"
         "Measured: thirty copies of a pupil of the Crossing eat about 390 of 420 pieces of food in a "
         "minute; brains without school eat 10 to 240.\n\n"
         "Its creatures are " +
             tribe(0) + ", in every habitat, and the hunters went to this school too."},
        {"LAB: DOTIO",
         "A pupil copies the enemies of a Dotio game in which the player stands still: they wander, "
         "and chase the player once they see it.\n\n"
         "Measured: a wanderer gives its senses little to go by, so the lessons teach little. Its "
         "pupils still forage best: 218 pieces in a minute in the meadow and 185 in the maze, to 209 "
         "and 116 before school.\n\n"
         "Its creatures are " +
             tribe(1) + ", in every habitat."},
        {"LAB: I4SIM",
         "A pupil copies the mobile robots of three factory floors: they drive to their next "
         "waypoint, wait for each other and pass.\n\n"
         "Measured: 71 pieces of food in a minute in the meadow and 112 in the maze, to 209 and 116 "
         "before school: driving in a factory is not grazing.\n\n"
         "Its creatures are " +
             tribe(2) + ", in every habitat."},
    };
    for (std::size_t place = 0; place < habitats.size(); ++place)
        reports.push_back(habitat_summary(place));
    return reports;
}

} // namespace evo
