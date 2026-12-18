#include "evo/configuration.h"

#include "cards.h"

#include <cstddef>
#include <stdexcept>
#include <string>

namespace evo {
namespace {
struct Named {
    std::string_view label, card;
};
/// Indexed by Configuration.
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
    {"ADA'S LINE", "evo.habitat.one_line"},
}};
} // namespace

Configuration configuration_of(const WorldSettings &settings) {
    switch (settings.habitat) {
    case Habitat::open:
        return Configuration::open_world;
    case Habitat::rift:
        return settings.tools ? Configuration::rift_with_tools : Configuration::rift;
    case Habitat::maze:
        return settings.hunters > 0 ? Configuration::maze_with_hunters : Configuration::maze;
    case Habitat::meadow:
        break;
    }
    if (settings.settling && settings.founders == 1 && settings.rescue_below == 0 && settings.hunters == 0)
        return Configuration::one_line;
    if (settings.settling)
        return settings.hunters > 0 ? Configuration::meadow_with_camps : Configuration::settlers;
    return settings.hunters > 0 ? Configuration::meadow_with_hunters : Configuration::meadow;
}

void found_one_line(WorldSettings &settings) {
    settings.founders = 1;
    settings.rescue_below = 0;
    settings.food_per_second = one_line_food_per_second;
    settings.food_at_start = one_line_food_at_start;
    settings.food_limit = one_line_food_limit;
    // Night and day (#1048): hunters come only by night, none of the world's own.
    settings.night.on = true;
    settings.hunter_rescue_below = 0;
}

WorldSettings one_line_settings() {
    WorldSettings settings;
    settings.habitat = Habitat::meadow;
    settings.settling = true;
    settings.movement = default_movement;
    found_one_line(settings);
    return settings;
}

std::string_view configuration_label(Configuration configuration) {
    return named.at(static_cast<std::size_t>(configuration)).label;
}

std::string_view configuration_card(Configuration configuration) {
    return named.at(static_cast<std::size_t>(configuration)).card;
}

kinetra::ui::ExplainCard configuration_explain_card(Configuration configuration) {
    const auto id = configuration_card(configuration);
    const auto cards = evo_cards();
    const auto *card = cards.find(id);
    if (!card)
        throw std::logic_error("Evo's docs have no card " + std::string(id));
    return *card;
}

} // namespace evo
