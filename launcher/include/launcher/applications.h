#pragma once
#include "demo/scenario.h"
#include "kinetra_lab/guide.h"
#include <cstddef>
#include <cstdint>
#include <memory>

#include <kinetra/runtime/launcher.h>
#include <optional>
#include <vector>

/// Composition of the bundled `kinetra` launcher: which applications it offers, in which
/// order, and how each one starts.
namespace launcher {

/// The bundled applications in menu order; the value is the registration index.
enum class Variant { demo, dotio, i4sim, evo };

/// What Evo's row starts; the value is the configuration index. The habitats are the rows of
/// its HABITATS page in this order, and the open world is a row of its configuration page. The
/// meadow and maze have hunter variants, the rift has a tools variant, and grazers can settle in
/// the meadow with camps or in the open world.
enum class EvoHabitat {
    meadow,
    meadow_with_hunters,
    maze,
    maze_with_hunters,
    rift,
    rift_with_tools,
    meadow_with_camps,
    open_world
};
/// Number of Evo's configurations: the habitats and the open world.
inline constexpr auto evo_habitat_count = static_cast<std::size_t>(EvoHabitat::open_world) + 1;
/// The rows of Evo's configuration page, in order: HABITATS and SCHOOLS open a page of their own,
/// OPEN WORLD starts the world of the release (SMB-M87/Kinetra-Lab#577).
enum class EvoPage { habitats, schools, open_world };
/// Number of rows of Evo's configuration page.
inline constexpr auto evo_page_rows = static_cast<std::size_t>(EvoPage::open_world) + 1;
/// Number of rows of Evo's HABITATS page: every configuration but the open world.
inline constexpr auto evo_habitat_rows = static_cast<std::size_t>(EvoHabitat::open_world);
/// Number of rows of Evo's SCHOOLS page: the three labs' schools and the four habitats'
/// (evo::school_summaries()). A row shows its report and starts nothing.
inline constexpr std::size_t evo_school_rows = 7;
/// The rows of Demo's configuration page, in order: LEARN lists the scenes from Gravity on, each
/// built around one mechanism; PLAY holds Terrain. BUILD stays hidden until a lab has an editor.
enum class DemoPage { learn, play };
/// Number of rows of Demo's configuration page.
inline constexpr auto demo_page_rows = static_cast<std::size_t>(DemoPage::play) + 1;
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
    /// The helper memory (skipped tour, gone hints) of every start of Demo, Dotio and i4sim,
    /// for a lab started alone, whose first session the executable built with it (alone.h).
    /// Null gives each of them a memory of its own for the run, as the launcher does.
    std::shared_ptr<kinetra_lab::GuideMemory> guide{};
};

/// Lab's launcher keys: no menu key and no Escape shutdown. Sessions leave through their
/// settings panel (SCENARIOS, DIFFICULTY or BLUEPRINTS, and EXIT), the LAUNCHER button of
/// the page that leads to (after BACK from a page below it, such as Demo's LEARN), and the
/// window's close button.
inline const kinetra::LauncherBindings bindings{std::nullopt, false};

/// Registrations of the bundled applications, indexed by Variant. Each factory resets the
/// camera to the application's initial view before creating the session.
///
/// Evo's founders go to school before its first meadow shows: a pupil of Demo's, of Dotio's
/// and of i4sim's AI (evo::school::grazer_founders with every school), and for a habitat with
/// hunters a pupil of Demo as their founder. That takes about two seconds in a Release build,
/// in which the window stands still. The registrations keep the founders, which follow from
/// the seed alone, so a later start of Evo from the same registrations is immediate.
std::vector<kinetra::ApplicationRegistration> applications(const Options &options);

/// The selection that starts `variant` directly with its configured scenario or difficulty;
/// Evo with its first habitat, the meadow without hunters, whose HABITATS page its settings
/// panel returns to.
kinetra::LaunchSelection selection(Variant variant, const Options &options);

} // namespace launcher
