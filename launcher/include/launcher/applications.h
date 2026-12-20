#pragma once
#include "demo/presentation/scene_file.h"
#include "demo/scenario.h"
#include "dotio/difficulty.h"
#include "kinetra_lab/guide.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include <kinetra/runtime/launcher.h>
#include <kinetra/simulation/log.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace launcher {

enum class Variant { demo, dotio, i4sim, evo };

enum class EvoHabitat {
    meadow,
    meadow_with_hunters,
    maze,
    maze_with_hunters,
    rift,
    rift_with_tools,
    meadow_with_camps,
    open_world,
    settlers,
    one_line,
    river
};
inline constexpr auto evo_habitat_count = static_cast<std::size_t>(EvoHabitat::river) + 1;
std::string evo_habitat_name(EvoHabitat habitat);
EvoHabitat evo_habitat_named(std::string_view name);
inline constexpr std::uint32_t evo_settlers_seed = 1;
inline constexpr std::array<EvoHabitat, evo_habitat_count> evo_cards{EvoHabitat::one_line,
                                                                     EvoHabitat::open_world,
                                                                     EvoHabitat::settlers,
                                                                     EvoHabitat::meadow_with_camps,
                                                                     EvoHabitat::river,
                                                                     EvoHabitat::meadow,
                                                                     EvoHabitat::meadow_with_hunters,
                                                                     EvoHabitat::maze,
                                                                     EvoHabitat::maze_with_hunters,
                                                                     EvoHabitat::rift,
                                                                     EvoHabitat::rift_with_tools};
constexpr std::size_t evo_card(EvoHabitat habitat) {
    std::size_t card = 0;
    while (evo_cards.at(card) != habitat)
        ++card;
    return card;
}
inline constexpr const char *my_scenes_row = "MY SCENES";
inline constexpr const char *save_as_file_row = "SAVE AS FILE";
inline constexpr std::size_t listed_problems = 5;
std::size_t demo_card(std::size_t scenario);
std::size_t demo_card(demo::Scenario scenario);

struct Options {
    int agents{};
    std::uint32_t seed{};
    std::size_t dotio_difficulty{};
    std::size_t demo_scenario{};
    EvoHabitat evo_habitat{EvoHabitat::one_line};
    std::shared_ptr<kinetra_lab::GuideMemory> guide{};
    std::shared_ptr<kinetra_lab::Store> store{std::make_shared<kinetra_lab::MemoryStore>()};
    std::shared_ptr<kinetra_lab::RunSettings> settings{};
    std::optional<demo::SceneFile> demo_file{};
    bool scene_files{};
    std::shared_ptr<kinetra_lab::PageFiles> page_files{};
    bool my_data{};
    kinetra::Log *log{};
};

inline const kinetra::LauncherBindings bindings{.menu_action = false, .escape_closes_menu = false};
kinetra::LauncherBindings launcher_bindings(const Options &options);

std::vector<kinetra::ApplicationRegistration> applications(const Options &options);

void attach_log(kinetra::Session *session, kinetra::Log *log);

std::pair<std::string, std::string> free_scene_entry(const kinetra_lab::Store &store, std::string_view lab,
                                                     const std::string &label);
std::string scene_place(const kinetra_lab::Store &store, const std::string &entry);

kinetra::LaunchSelection selection(Variant variant, const Options &options);
kinetra::LaunchSelection scene_selection(const Options &options,
                                         const std::vector<kinetra::ApplicationRegistration> &registrations);

}
