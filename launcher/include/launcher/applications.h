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

/// Composition of the bundled `kinetra` launcher: which applications it offers, in which
/// order, and how each one starts.
namespace launcher {

/// The bundled applications in menu order; the value is the registration index.
enum class Variant { demo, dotio, i4sim, evo };

/// What Evo's row starts; the value is the configuration index (evo::Configuration). The
/// meadow and maze have hunter variants, the rift has a tools variant, and grazers settle in
/// the meadow with camps, among hunters, and as the settlers, without; the open world is the
/// world of the release. The settlers start on seed 1 whatever the launcher's seed: the
/// settling run of the release film, in which a tribe climbs from fire to an engine. Ada's line
/// is the settlers' meadow founded by one grazer, the first step of Evo's redesign (#945).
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
    one_line
};
/// Number of Evo's configurations.
inline constexpr auto evo_habitat_count = static_cast<std::size_t>(EvoHabitat::one_line) + 1;
/// The name `kinetra --habitat` takes for `habitat`: its label's words in lower case, joined by
/// '-' as still_name() joins them: "meadow", "meadow-with-hunters", "ada-s-line".
std::string evo_habitat_name(EvoHabitat habitat);
/// The habitat named `name` (evo_habitat_name()); throws std::invalid_argument, naming them
/// all, for any other name.
EvoHabitat evo_habitat_named(std::string_view name);
/// The seed the settlers start on: the release film's (SMB-M87/Kinetra-Lab#636).
inline constexpr std::uint32_t evo_settlers_seed = 1;
/// Evo's configuration page, a card per world, in order: Ada's line first, where Evo starts
/// (#1032), then the open world and the two worlds of camps, where the release's story is, then
/// the meadow, maze and rift with their variants.
inline constexpr std::array<EvoHabitat, evo_habitat_count> evo_cards{
    EvoHabitat::one_line, EvoHabitat::open_world,
    EvoHabitat::settlers, EvoHabitat::meadow_with_camps,
    EvoHabitat::meadow,   EvoHabitat::meadow_with_hunters,
    EvoHabitat::maze,     EvoHabitat::maze_with_hunters,
    EvoHabitat::rift,     EvoHabitat::rift_with_tools};
/// The card of `habitat` on Evo's configuration page.
constexpr std::size_t evo_card(EvoHabitat habitat) {
    std::size_t card = 0;
    while (evo_cards.at(card) != habitat)
        ++card;
    return card;
}
/// The cards of Demo's MY SCENES or SAVE AS FILE page, which follow its built-ins when
/// Options::scene_files lists them.
inline constexpr const char *my_scenes_row = "MY SCENES";
inline constexpr const char *save_as_file_row = "SAVE AS FILE";
/// The most problems a broken scene's preview card lists before "and n more".
inline constexpr std::size_t listed_problems = 5;
/// The card of Demo's scene `scenario`, an index into demo::scenario_labels(), on Demo's page:
/// the scenes from Gravity on, each built around one mechanism, then Terrain. Throws
/// std::out_of_range when Demo has no such scene.
std::size_t demo_card(std::size_t scenario);
/// The card of Demo's scene `scenario`.
std::size_t demo_card(demo::Scenario scenario);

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
    /// The world `--variant evo` starts (`kinetra --habitat`): Ada's line unless given (#1032).
    EvoHabitat evo_habitat{EvoHabitat::one_line};
    /// The helper memory (the run's CALM MODE, SOUND and store) of every start of the lab, for a
    /// lab started alone, whose first session the executable built with it (alone.h).
    /// Null gives each of them a memory of its own for the run, as the launcher does, all
    /// sharing the run's settings (`settings`): CALM MODE and SOUND hold in every lab.
    std::shared_ptr<kinetra_lab::GuideMemory> guide{};
    /// The run's store, put into the memory of every lab (GuideMemory::store) where `guide` is
    /// null; a given `guide` keeps its own. A MemoryStore unless the program a person started
    /// sets the store of its data folder (kinetra_lab::run_store): captures and tests keep this
    /// one, so a person's saved data never changes them. Never null.
    std::shared_ptr<kinetra_lab::Store> store{std::make_shared<kinetra_lab::MemoryStore>()};
    /// The run's saved settings (CALM MODE and SOUND), which every
    /// lab's memory shares where `guide` is null. Null reads them from `store` in applications();
    /// the launcher reads them itself first, to give its menu's clicks the saved SOUND.
    std::shared_ptr<kinetra_lab::RunSettings> settings{};
    /// Demo's scene file read from disk to start at once (`kinetra --scene FILE`), playable. It is
    /// a configuration of Demo that no row lists (scene_selection()).
    std::optional<demo::SceneFile> demo_file{};
    /// Whether Demo's page ends with MY SCENES and SAVE AS FILE. Off: the launcher's
    /// pages hold the built-ins alone until the `+` card brings a person's scenes back (#919, #502
    /// step 6); the scene files of the code and `--scene` stay.
    bool scene_files{};
    /// The web page's download, file picker and reload (kinetra_lab::page_files()): with them MY
    /// DATA offers EXPORT and IMPORT of `store`; null (the desktop, captures and tests) gives it
    /// one row that names the data folder (my_data.h, #475 step 5).
    std::shared_ptr<kinetra_lab::PageFiles> page_files{};
    /// Whether every lab's settings panel has MY DATA's rows over `store` and `page_files`, and its
    /// sessions show their notices (MyData and WithMyData in my_data.h, #937): on in the program a
    /// person starts. Off (captures and tests), the sessions are the labs' own and their panels have
    /// no MY DATA. Only for the memories applications() makes itself: with a given `guide`, which
    /// keeps its own rows, the flag does nothing, and the sessions are not wrapped either.
    bool my_data{};
    /// The run's log (kinetra_lab::RunLog), which the program owns and keeps alive for the run:
    /// every lab session applications() starts writes `<lab>.session` `started` with its
    /// configuration and the seed. Null logs nothing.
    kinetra::Log *log{};
};

/// Lab's launcher keys: no menu action and no Escape shutdown. Sessions leave through their
/// settings panel (SCENARIOS, DIFFICULTY or BLUEPRINTS, and EXIT), the LAUNCHER button of
/// the top bar's LAUNCHER, and the window's close button.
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
/// Dotio's page holds its difficulties alone, a pick plays (#941). With Options::scene_files, Demo
/// lists a person's scene files of `store` (kinetra_lab::user_scenes(): `demo/scenes/*.json`) under
/// MY SCENES, anew whenever Demo's page opens and whenever a session of Demo returns to the menu
/// (ApplicationRegistration::refresh, #919), so a scene SAVE AS FILE wrote, or a file added or changed
/// in the data folder, shows at once: a playable one starts from the file as it is then, a broken one
/// only shows its problems. SAVE AS FILE shows only on a store that is a folder, not with
/// Options::page_files (the web build). The configurations after the built-ins keep their indices for
/// the run: the scene file of the options, if any, then one per SAVE AS FILE row, then one per scene
/// in the order the run first listed them, which MY SCENES's cards follow too; a scene gone from the store
/// keeps its configuration, which then says so, and its card's place, where a card says so.
///
/// Every registration has a preview factory for the menu's overlay (README, "How it works"): on
/// kinetra_lab::preview_memory(), silent and writing nothing; null for Evo's worlds, MY DATA, a
/// person's scenes, SAVE AS FILE and i4sim's blueprint screen, which keep their stills.
std::vector<kinetra::ApplicationRegistration> applications(const Options &options);

/// Gives `session`, when it is a lab's (kinetra_lab::Session), the run's `log`
/// (kinetra_lab::Session::attach_log()), and when it is Evo's SchoolWait, the world it builds
/// (SchoolWait::attach_log()); nothing for null or another session.
void attach_log(kinetra::Session *session, kinetra::Log *log);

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
/// Evo with Options::evo_habitat, Ada's line unless given; i4sim with its blueprint screen.
kinetra::LaunchSelection selection(Variant variant, const Options &options);
/// The selection that starts the scene file of `options` (Options::demo_file) in `registrations`, those of
/// applications(options); throws std::invalid_argument without one.
kinetra::LaunchSelection scene_selection(const Options &options,
                                         const std::vector<kinetra::ApplicationRegistration> &registrations);

} // namespace launcher
