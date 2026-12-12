#pragma once

// Which of Evo's configurations a world is, as the launcher offers them and the window names
// them, with the explain card that says what the world tests (SMB-M87/Kinetra-Lab#643).

#include "evo/world.h"

#include <kinetra/view/ui/explain.h>

#include <array>
#include <string_view>

namespace evo {

/// The worlds the launcher starts, by its index (launcher::EvoHabitat): the four habitats,
/// the meadow and the maze with hunters, the rift with tools, the meadow with camps, the open
/// world of the release and the settlers, a meadow with camps and no hunters.
enum class Configuration {
    meadow,
    meadow_with_hunters,
    maze,
    maze_with_hunters,
    rift,
    rift_with_tools,
    meadow_with_camps,
    open_world,
    settlers
};
/// Every configuration, in the order of the enumeration.
inline constexpr std::array<Configuration, 9> configurations{Configuration::meadow,
                                                             Configuration::meadow_with_hunters,
                                                             Configuration::maze,
                                                             Configuration::maze_with_hunters,
                                                             Configuration::rift,
                                                             Configuration::rift_with_tools,
                                                             Configuration::meadow_with_camps,
                                                             Configuration::open_world,
                                                             Configuration::settlers};

/// The configuration that `settings` runs, or the nearest one for a mix the launcher does not
/// offer (the program's options combine freely): the open habitat is the open world; the rift
/// is the rift with tools when it has tools; a settling meadow is the meadow with camps with
/// hunters and the settlers without; a meadow or maze with hunters is its hunters'
/// configuration; else the bare habitat.
Configuration configuration_of(const WorldSettings &settings);
/// The name the window shows for `configuration`, in capitals, as the launcher's row spells
/// it: `MEADOW WITH HUNTERS`, `OPEN WORLD`.
std::string_view configuration_label(Configuration configuration);
/// The id of the explain card of `configuration`, `evo.habitat.<name>`, such as
/// `evo.habitat.maze_with_hunters`: what the world is, what it tests and what to watch for
/// (labs/evo/docs/cards.md, "The worlds").
std::string_view configuration_card(Configuration configuration);
/// The explain card of `configuration` (configuration_card()), as the launcher shows it on the
/// row that starts the world. Throws std::logic_error when the docs lack it.
kinetra::ui::ExplainCard configuration_explain_card(Configuration configuration);

} // namespace evo
