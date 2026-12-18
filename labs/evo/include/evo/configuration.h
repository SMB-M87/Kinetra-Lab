#pragma once

// Which of Evo's configurations a world is, as the launcher offers them and the window names
// them, with the explain card that says what the world tests (SMB-M87/Kinetra-Lab#643).

#include "evo/world.h"

#include <kinetra/view/ui/explain.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace evo {

/// The worlds the launcher starts, by its index (launcher::EvoHabitat): the four habitats,
/// the meadow and the maze with hunters, the rift with tools, the meadow with camps, the open
/// world of the release, the settlers, a meadow with camps and no hunters, and one line, the
/// settlers' meadow founded by one grazer whose name the seed draws (line_name()) (direction D, #945).
enum class Configuration {
    meadow,
    meadow_with_hunters,
    maze,
    maze_with_hunters,
    rift,
    rift_with_tools,
    meadow_with_camps,
    open_world,
    settlers,
    one_line
};
/// Every configuration, in the order of the enumeration.
inline constexpr std::array<Configuration, 10> configurations{Configuration::meadow,
                                                              Configuration::meadow_with_hunters,
                                                              Configuration::maze,
                                                              Configuration::maze_with_hunters,
                                                              Configuration::rift,
                                                              Configuration::rift_with_tools,
                                                              Configuration::meadow_with_camps,
                                                              Configuration::open_world,
                                                              Configuration::settlers,
                                                              Configuration::one_line};

/// The configuration that `settings` runs, or the nearest one for a mix the launcher does not
/// offer (the program's options combine freely): the open habitat is the open world; the rift
/// is the rift with tools when it has tools; a settling meadow is the meadow with camps with
/// hunters and the settlers without, unless one founder started it with no rescue and no
/// hunters, which is one line; a meadow or maze with hunters is its hunters' configuration;
/// else the bare habitat.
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

/// Makes `settings` a world of one line (#945, #1032): one grazer founder, no grazer walks in
/// when the line thins, so it may die out, and a sparse meadow that grows back slowly, which
/// keeps the line a family of about ten by the first night with FIRE and HUT on time (#999,
/// findings.md#a-sparse-meadow-for-one-line); and night and day with the hunters that come by
/// night, kept off by a fire's light (NightSettings, #1048, findings.md#night-and-day-for-one-line),
/// so no hunter of its own and no hunter rescue. The program's `--one-founder` and the
/// launcher's ONE LINE both found their world with it. Leaves everything else alone.
void found_one_line(WorldSettings &settings);
/// The settings of ONE LINE as the launcher founds it: the settling meadow without hunters by day,
/// moving as founded worlds do (default_movement), made one line by found_one_line(). The same
/// world as `kinetra_evo --graduates --settle --one-founder` founds, given the same founders.
WorldSettings one_line_settings();
/// The food of a world of one line (found_one_line()).
inline constexpr float one_line_food_per_second = 2;
inline constexpr int one_line_food_at_start = 60, one_line_food_limit = 160;

/// The names a seed can give the founder of one line (#1050): short, in capitals, none of the
/// names the camera gives at a hand-over (TOLA, KAI, ...) nor the first child's BO.
extern const std::array<std::string_view, 48> line_names;
/// The name of the founder of one line in a world of `seed` (#1050): one draw
/// (kinetra::uniform_index) from a generator of its own, seeded `seed + name_stream`, so the
/// world's streams do not move and a seed keeps its run. The same seed gives the same name on
/// every platform; seed 1 gives the name the tests record.
std::string_view line_name(std::uint32_t seed);
/// `name` (in capitals, as line_name() gives it) as a sentence writes it: "Yara".
std::string written_name(std::string_view name);
} // namespace evo
