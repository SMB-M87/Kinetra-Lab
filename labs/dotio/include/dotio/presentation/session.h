#pragma once
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <cstddef>
#include <cstdint>
#include <kinetra/runtime/ui/end_screen.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {
/// Difficulty names in menu order (EASY, MEDIUM, HARD, LEGENDARY). Sessions take an index into it,
/// so callers such as the launcher need not know Dotio's difficulty type.
std::vector<std::string> difficulty_names();
/// One line per difficulty, in the order of difficulty_names(), saying what it leads to: how
/// many enemies at once, how many hits each takes and how they move and fire.
std::vector<std::string> difficulty_summaries();
/// Index of a difficulty given as easy, medium, hard or legendary. Throws std::invalid_argument
/// for any other name.
std::size_t difficulty_index(std::string_view name);
/// Index of MEDIUM, the default difficulty.
inline constexpr std::size_t default_difficulty = 1;
/// The action rows Dotio's settings panel adds after MY DATA's, before the help sections:
/// RESET HUD (SMB-M87/Kinetra-Lab#943). A tool that finds a help section's row by its label
/// passes it to kinetra_lab::settings_row().
inline constexpr std::size_t settings_action_rows = 1;
class Application;

/// A Dotio session that also shows the application it runs.
///
/// Input alone cannot tell a tool where the enemies are, and a script cannot follow every
/// decision of the AI in advance. A tool that plays the game, such as the capture tool's
/// scripted player, reads the world here and answers with ordinary input.
class Session : public kinetra_lab::Session {
  public:
    /// The application this session advances and draws; it lives as long as the session.
    /// For reading between two advance() calls. The session owns the rules: a caller that
    /// changes the application bypasses them.
    virtual Application &application() = 0;
    /// The end screen while it shows after a death, or null while a round runs or the world
    /// slows to a stop (#476): what a tool or a test reads of it between two advance() calls.
    virtual const kinetra::ui::EndScreen *end_screen() const = 0;
    /// The seed of the world that runs: the one the session was created with, until the end
    /// screen starts another (#477). The end screen shows it.
    virtual std::uint32_t seed() const = 0;
};

/// Creates a Dotio session at the difficulty with index `difficulty`; throws
/// std::invalid_argument for an index outside difficulty_names(). The caller sets the
/// camera to dotio::initial_zoom for a fresh start. Each session owns its own world. `guide` is
/// what the guide remembers across the run's Dotio sessions (the launcher's), or a fresh one
/// when null.
std::unique_ptr<Session> create_session(std::uint32_t seed, std::size_t difficulty,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide = {});
} // namespace dotio
