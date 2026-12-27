#include "evo/configuration.h"

#include "cards.h"

#include <kinetra/simulation/random.h>

#include <cctype>
#include <cstddef>
#include <random>
#include <stdexcept>
#include <string>

namespace evo {
namespace {
struct Named {
    std::string_view label, card;
};
constexpr std::array<Named, configurations.size()> named{{
    {"MEADOW", "evo.habitat.meadow"},
    {"MEADOW WITH HUNTERS", "evo.habitat.meadow_with_hunters"},
    {"MAZE", "evo.habitat.maze"},
    {"MAZE WITH HUNTERS", "evo.habitat.maze_with_hunters"},
    {"RIFT", "evo.habitat.rift"},
    {"RIFT WITH TOOLS", "evo.habitat.rift_with_tools"},
    {"MEADOW WITH CAMPS", "evo.habitat.meadow_with_camps"},
    {"OPEN WORLD", "evo.habitat.open_world"},
    {"SETTLERS", "evo.habitat.settlers"},
    {"ONE LINE", "evo.habitat.one_line"},
    {"RIVER", "evo.habitat.river"},
}};
constexpr std::array<std::string_view, region_count> start_cards{"evo.start.meadow", "evo.start.maze",
                                                                 "evo.start.rift", "evo.start.river"};
constexpr std::uint32_t name_stream = 0x4e414d45u;

}

const std::array<std::string_view, 48> line_names{
    "ADA",  "NIA",  "OTTO", "LENA", "YARA", "EMIL", "NOOR", "AMIR", "ELIF", "JUNO", "TEO",  "ANIK",
    "ZOE",  "MILO", "INA",  "OLE",  "RIA",  "TAMI", "KIRA", "NILS", "AYLA", "DARA", "ESRA", "FINN",
    "GAIA", "HUGO", "ILSE", "JANA", "KOFI", "LEO",  "MAJA", "NEDA", "ORLA", "PIA",  "QUIN", "RUNE",
    "SAMI", "TIKO", "UMA",  "VERA", "WREN", "XAN",  "YUKI", "ZEKE", "ALBA", "BRAM", "CORA", "DEV"};

std::string_view line_name(std::uint32_t seed) {
    std::mt19937 random(seed + name_stream);
    const int drawn = kinetra::uniform_index(random, static_cast<int>(line_names.size()));
    return line_names.at(static_cast<std::size_t>(drawn));
}

std::string written_name(std::string_view name) {
    std::string written(name);
    for (std::size_t index = 1; index < written.size(); ++index)
        written[index] = static_cast<char>(std::tolower(static_cast<unsigned char>(written[index])));
    return written;
}

Configuration configuration_of(const WorldSettings &settings) {
    switch (settings.habitat) {
    case Habitat::open:
        return Configuration::open_world;
    case Habitat::rift:
        return settings.tools ? Configuration::rift_with_tools : Configuration::rift;
    case Habitat::maze:
        return settings.hunters > 0 ? Configuration::maze_with_hunters : Configuration::maze;
    case Habitat::river:
        return Configuration::river;
    case Habitat::regions:
        switch (settings.start) {
        case Region::meadow:
            return Configuration::one_line;
        case Region::maze:
            return Configuration::maze;
        case Region::rift:
            return Configuration::rift;
        case Region::river:
            return Configuration::river;
        }
        break;
    case Habitat::meadow:
        break;
    }
    if (settings.settling && settings.founders == 1 && settings.rescue_below == 0 && settings.hunters == 0)
        return Configuration::one_line;
    if (settings.settling)
        return settings.hunters > 0 ? Configuration::meadow_with_camps : Configuration::settlers;
    return settings.hunters > 0 ? Configuration::meadow_with_hunters : Configuration::meadow;
}

bool tells_one_line(const WorldSettings &settings) {
    const auto configuration = configuration_of(settings);
    return configuration == Configuration::one_line || configuration == Configuration::river ||
           settings.habitat == Habitat::regions;
}

void found_one_line(WorldSettings &settings) {
    settings.founders = 1;
    settings.rescue_below = 0;
    settings.food_per_second = one_line_food_per_second;
    settings.food_at_start = one_line_food_at_start;
    settings.food_limit = one_line_food_limit;
    settings.night.on = true;
    settings.hunter_rescue_below = 0;
}

void live_as_in_the_launcher(WorldSettings &settings) {
    if (settings.habitat == Habitat::regions && settings.founders == 1)
        settings.carcasses.on = launcher_carcasses;
}

WorldSettings one_line_settings() {
    WorldSettings settings;
    settings.habitat = Habitat::meadow;
    settings.settling = true;
    settings.movement = default_movement;
    found_one_line(settings);
    return settings;
}

WorldSettings river_settings() {
    auto settings = one_line_settings();
    settings.habitat = Habitat::river;
    return settings;
}

WorldSettings regions_settings(Region start) {
    auto settings = one_line_settings();
    settings.habitat = Habitat::regions;
    settings.start = start;
    live_as_in_the_launcher(settings);
    return settings;
}

std::string_view configuration_label(Configuration configuration) {
    return named.at(static_cast<std::size_t>(configuration)).label;
}

std::string_view configuration_card(Configuration configuration) {
    return named.at(static_cast<std::size_t>(configuration)).card;
}

std::string_view world_card(const WorldSettings &settings) {
    return settings.habitat == Habitat::regions ? start_cards.at(static_cast<std::size_t>(settings.start))
                                                : configuration_card(configuration_of(settings));
}

kinetra::ui::ExplainCard world_explain_card(const WorldSettings &settings) {
    const auto id = world_card(settings);
    const auto cards = evo_cards();
    const auto *card = cards.find(id);
    if (!card)
        throw std::logic_error("Evo's docs have no card " + std::string(id));
    return *card;
}

}
