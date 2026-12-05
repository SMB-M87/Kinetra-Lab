#pragma once
#include <cstddef>
#include <cstdint>
#include <kinetra/runtime/launcher.h>
#include <optional>
#include <vector>

/// Composition of the bundled `kinetra` launcher: which applications it offers, in which
/// order, and how each one starts.
namespace launcher {

/// The bundled applications in menu order; the value is the registration index.
enum class Variant { demo, dotio, i4sim, evo };

/// What Evo's row offers, in the order of its configuration page; the value is the
/// configuration index. The meadow and maze have hunter variants, the rift has a tools variant,
/// and the last is a meadow with hunters where the grazers settle: camps, fire and what follows.
enum class EvoHabitat {
    meadow,
    meadow_with_hunters,
    maze,
    maze_with_hunters,
    rift,
    rift_with_tools,
    meadow_with_camps
};
/// Number of options on Evo's configuration page.
inline constexpr auto evo_habitat_count = static_cast<std::size_t>(EvoHabitat::meadow_with_camps) + 1;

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
};

/// Lab's launcher keys: no menu key and no Escape shutdown. Sessions leave through their
/// settings panel (SCENARIOS, DIFFICULTY or BLUEPRINTS, and EXIT), the LAUNCHER button of
/// the page that leads to, and the window's close button.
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
/// Evo with its first habitat, the meadow without hunters.
kinetra::LaunchSelection selection(Variant variant, const Options &options);

} // namespace launcher
