#include "demo/scenario.h"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace demo {
namespace {
struct Entry {
    Scenario scenario;
    std::string_view name;
    std::string_view label;
    std::string_view summary;
};

constexpr std::array entries{
    Entry{Scenario::terrain, "terrain", "TERRAIN",
          "A seeded world that streams in as you explore it: click to plan routes through it."},
    Entry{Scenario::gravity, "gravity", "GRAVITY",
          "Shapes fall onto ramps: pause and step single ticks to examine their contacts."},
    Entry{Scenario::maze, "maze", "MAZE",
          "Six agents shuttle across a labyrinth: click a far cell to send the player."},
    Entry{Scenario::doorway, "doorway", "DOORWAY",
          "Two groups shuttle through one opening: compare reciprocal and legacy avoidance."},
    Entry{Scenario::corridor, "corridor", "CORRIDOR",
          "Two groups of six swap ends through a narrow corridor: try PASSING."},
    Entry{Scenario::crossing, "crossing", "CROSSING",
          "Two groups of six cross at right angles: try PASSING."},
    Entry{Scenario::circle, "circle", "CIRCLE",
          "Sixteen agents cross a circle to the far side and come back."},
    Entry{Scenario::bottleneck, "bottleneck", "BOTTLENECK",
          "Sixteen agents leave a room through one narrow exit and come back."},
    Entry{Scenario::chaos, "chaos", "CHAOS", "Forty agents travel to seeded random points between pillars."},
    Entry{Scenario::fleet, "fleet", "FLEET", "Formations follow lures around an oval and meet head-on."},
    Entry{Scenario::swarm, "swarm", "SWARM", "A swarm flows along a figure eight."},
    Entry{Scenario::rally, "rally", "RALLY",
          "Forty agents cross between six pillars to a block of slots and back home."},
    Entry{Scenario::rush_hour, "rush-hour", "RUSH HOUR",
          "Groups enter on a timetable and share one gap, until the second door opens for a while."}};
}

std::vector<std::string> scenario_labels() {
    std::vector<std::string> labels;
    labels.reserve(entries.size());
    for (const auto &entry : entries)
        labels.emplace_back(entry.label);
    return labels;
}

std::string scenario_choices() {
    std::string choices;
    for (const auto &entry : entries) {
        if (!choices.empty())
            choices += '|';
        choices += entry.name;
    }
    return choices;
}

std::string_view scenario_label(Scenario scenario) {
    return entries.at(static_cast<std::size_t>(scenario)).label;
}

std::string_view scenario_name(Scenario scenario) {
    return entries.at(static_cast<std::size_t>(scenario)).name;
}

std::string_view scenario_summary(Scenario scenario) {
    return entries.at(static_cast<std::size_t>(scenario)).summary;
}

Scenario scenario_at(std::size_t index) {
    return entries.at(index).scenario;
}

Scenario parse_scenario(std::string_view name) {
    const auto entry = std::ranges::find(entries, name, &Entry::name);
    if (entry == entries.end())
        throw std::invalid_argument(
            "Demo scenario must be terrain, gravity, maze, doorway, corridor, crossing, "
            "circle, bottleneck, chaos, fleet, swarm, rally or rush-hour");
    return entry->scenario;
}
}
