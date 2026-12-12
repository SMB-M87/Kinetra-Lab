#pragma once
#include "demo/presentation/scene_file.h"
#include "demo/scenario.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/balance_file.h"
#include "kinetra_lab/guide.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include <kinetra/runtime/launcher.h>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// Composition of the bundled `kinetra` launcher: which applications it offers, in which
/// order, and how each one starts.
namespace launcher {

/// The bundled applications in menu order; the value is the registration index.
enum class Variant { demo, dotio, i4sim, evo };

/// What Evo's row starts; the value is the configuration index (evo::Configuration). The
/// meadow and maze have hunter variants, the rift has a tools variant, and grazers settle in
/// the meadow with camps, among hunters, and as the settlers, without; the open world is the
/// world of the release. The settlers start on seed 1 whatever the launcher's seed: the
/// settling run of the release film, in which a tribe climbs from fire to an engine.
enum class EvoHabitat {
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
/// Number of Evo's configurations.
inline constexpr auto evo_habitat_count = static_cast<std::size_t>(EvoHabitat::settlers) + 1;
/// The seed the settlers start on: the release film's (SMB-M87/Kinetra-Lab#636).
inline constexpr std::uint32_t evo_settlers_seed = 1;
/// The rows of Evo's configuration page, as Demo's: LEARN reports where its creatures learned,
/// a row per school, and starts nothing; PLAY starts its worlds. BUILD stays hidden until Evo
/// has scenes of a person's own.
enum class EvoPage { learn, play };
/// Number of rows of Evo's configuration page.
inline constexpr auto evo_page_rows = static_cast<std::size_t>(EvoPage::play) + 1;
/// Number of rows of Evo's LEARN page: the three labs' schools and the four habitats'
/// (evo::school_summaries()). A row shows its report and starts nothing.
inline constexpr std::size_t evo_school_rows = 7;
/// Evo's PLAY page, in order: the open world and the two worlds of camps first, where the
/// release's story is, then the meadow, maze and rift with their variants.
inline constexpr std::array<EvoHabitat, evo_habitat_count> evo_play_rows{
    EvoHabitat::open_world,          EvoHabitat::settlers, EvoHabitat::meadow_with_camps, EvoHabitat::meadow,
    EvoHabitat::meadow_with_hunters, EvoHabitat::maze,     EvoHabitat::maze_with_hunters, EvoHabitat::rift,
    EvoHabitat::rift_with_tools};
/// The row of `habitat` on Evo's PLAY page.
constexpr std::size_t evo_play_row(EvoHabitat habitat) {
    std::size_t row = 0;
    while (evo_play_rows.at(row) != habitat)
        ++row;
    return row;
}
/// The rows of Demo's configuration page, in order: LEARN lists the scenes from Gravity on, each
/// built around one mechanism; PLAY holds Terrain; BUILD holds a person's scene files (MY SCENES)
/// and SAVE AS FILE, which writes a built-in scene as one (#502).
enum class DemoPage { learn, play, build };
/// Number of rows of Demo's configuration page.
inline constexpr auto demo_page_rows = static_cast<std::size_t>(DemoPage::build) + 1;
/// The rows of a lab's MY SCENES or SAVE AS FILE page, or of BUILD, that lead somewhere: Demo's
/// BUILD page, and Dotio's page after its difficulties.
inline constexpr const char *my_scenes_row = "MY SCENES";
inline constexpr const char *save_as_file_row = "SAVE AS FILE";
/// Number of rows of Dotio's configuration page: a row per difficulty, then MY SCENES and
/// SAVE AS FILE.
inline constexpr std::size_t dotio_page_rows = dotio::difficulty_presets.size() + 2;
/// The most problems a broken scene's preview card lists before "and n more".
inline constexpr std::size_t listed_problems = 5;
/// Where a Demo scene is listed: the row of its section on Demo's page, and its row on the
/// section's page of `rows` rows.
struct DemoRow {
    DemoPage section{};
    std::size_t row{}, rows{};
};
/// The row of Demo's scene `scenario`, an index into demo::scenario_labels(); throws
/// std::out_of_range when Demo has no such scene.
DemoRow demo_scene_row(std::size_t scenario);
/// The row of Demo's scene `scenario`.
DemoRow demo_scene_row(demo::Scenario scenario);

/// Choices that apply to every launch of one program run.
struct Options {
    /// Number of initial Demo terrain agents, 0..300.
    int agents{};
    /// World seed shared by all applications.
    std::uint32_t seed{};
    /// Default Dotio difficulty, an index into dotio::difficulty_names().
    std::size_t dotio_difficulty{};
    /// Default Demo scenario, an index into demo::scenario_labels().
    std::size_t demo_scenario{};
    /// The helper memory (skipped tour, gone hints) of every start of the lab, for a lab
    /// started alone, whose first session the executable built with it (alone.h).
    /// Null gives each of them a memory of its own for the run, as the launcher does, all
    /// sharing the run's settings (`settings`): CALM MODE and SOUND hold in every lab.
    std::shared_ptr<kinetra_lab::GuideMemory> guide{};
    /// The run's store, put into the memory of every lab (GuideMemory::store) where `guide` is
    /// null; a given `guide` keeps its own. A MemoryStore unless the program a person started
    /// sets the store of its data folder (kinetra_lab::run_store): captures and tests keep this
    /// one, so a person's saved data never changes them. Never null.
    std::shared_ptr<kinetra_lab::Store> store{std::make_shared<kinetra_lab::MemoryStore>()};
    /// The run's saved settings (CALM MODE, SOUND, and each lab's tour and hints), which every
    /// lab's memory shares where `guide` is null. Null reads them from `store` in applications();
    /// the launcher reads them itself first, to give its menu's clicks the saved SOUND.
    std::shared_ptr<kinetra_lab::RunSettings> settings{};
    /// A scene file read from disk to start at once (`kinetra --scene FILE`), playable: Demo's or
    /// Dotio's, at most one of the two. It is a configuration of its lab that no row lists
    /// (scene_selection()).
    std::optional<demo::SceneFile> demo_file{};
    std::optional<dotio::DecodedBalance> dotio_file{};
    /// Whether Demo and Dotio list MY SCENES and SAVE AS FILE. The web page sets it false until a
    /// page can upload and download a scene file (#502, step 6): browser storage is no file a
    /// text editor opens.
    bool scene_files{true};
    /// The web page's download, file picker and reload (kinetra_lab::page_files()): with them MY
    /// DATA offers EXPORT and IMPORT of `store`; null (the desktop, captures and tests) gives it
    /// one row that names the data folder (my_data.h, #475 step 5).
    std::shared_ptr<kinetra_lab::PageFiles> page_files{};
};

/// Lab's launcher keys: no menu action and no Escape shutdown. Sessions leave through their
/// settings panel (SCENARIOS, DIFFICULTY or BLUEPRINTS, and EXIT), the LAUNCHER button of
/// the page that leads to (after BACK from a page below it, such as Demo's LEARN), and the
/// window's close button.
inline const kinetra::LauncherBindings bindings{.menu_action = false, .escape_closes_menu = false};

/// Registrations of the bundled applications, indexed by Variant, then MY DATA (my_data.h), the
/// row for what the launcher keeps between runs. Each lab's factory resets the
/// camera to the application's initial view before creating the session.
///
/// Evo's founders go to school before its first meadow shows: a pupil of Demo's, of Dotio's
/// and of i4sim's AI (evo::school::grazer_founders with every school), and for a habitat with
/// hunters a pupil of Demo as their founder. That takes about two seconds in a Release build,
/// in which the window stands still. The registrations keep the founders, which follow from
/// the seed alone, so a later start of Evo on the same seed from the same registrations is
/// immediate; the settlers, on a seed of their own, go to school once more.
///
/// Demo and Dotio list a person's scene files of `store` (kinetra_lab::user_scenes(): Demo's
/// `demo/scenes/*.json`, Dotio's `dotio/scenes/*.json`) under MY SCENES, read when this is
/// called: a playable one starts from the file as it is then, a broken one only shows its
/// problems. Their configurations go on after the built-ins: one per playable scene, then one
/// per SAVE AS FILE row, then the scene file of the options, if any.
std::vector<kinetra::ApplicationRegistration> applications(const Options &options);

/// The name and store entry under which SAVE AS FILE writes the built-in `label` of lab `lab`:
/// `label` and kinetra_lab::scene_entry(), or, when `store` holds that entry already, `label 2`,
/// `label 3` and so on until the entry is free, so a person's file is never written over: the
/// entry of `label n` is the label's slug, shortened when needed, then `-n`, so it always ends.
/// Throws what reading `store` throws.
std::pair<std::string, std::string> free_scene_entry(const kinetra_lab::Store &store, std::string_view lab,
                                                     const std::string &label);
/// Where entry `entry` of `store` is, in words for a person: the file's path in a data folder,
/// or that a memory store keeps it until the program ends.
std::string scene_place(const kinetra_lab::Store &store, const std::string &entry);

/// The selection that starts `variant` directly with its configured scenario or difficulty;
/// Evo with its first habitat, the meadow without hunters, whose PLAY page its settings panel
/// returns to.
kinetra::LaunchSelection selection(Variant variant, const Options &options);
/// The selection that starts the scene file of `options` (Options::demo_file or ::dotio_file)
/// in `registrations`, those of applications(options); throws std::invalid_argument without one.
kinetra::LaunchSelection scene_selection(const Options &options,
                                         const std::vector<kinetra::ApplicationRegistration> &registrations);

} // namespace launcher
