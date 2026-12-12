#pragma once
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {
/// Difficulty names in menu order (EASY, MEDIUM, HARD). Sessions take an index into it,
/// so callers such as the launcher need not know Dotio's difficulty type.
std::vector<std::string> difficulty_names();
/// One line per difficulty, in the order of difficulty_names(), saying what it leads to: how
/// many enemies at once, how many hits each takes and how they move and fire.
std::vector<std::string> difficulty_summaries();
/// Index of a difficulty given as easy, medium or hard. Throws std::invalid_argument
/// for any other name.
std::size_t difficulty_index(std::string_view name);
/// Index of MEDIUM, the default difficulty.
inline constexpr std::size_t default_difficulty = 1;
class Application;
struct Balance;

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
    /// Whether this session runs a person's own balance rather than a built-in difficulty's
    /// preset; a round on one does not count for the difficulty's record.
    [[nodiscard]] virtual bool own_scene() const = 0;
};

/// Creates a Dotio session at the difficulty with index `difficulty`; throws
/// std::invalid_argument for an index outside difficulty_names(). The caller sets the
/// camera to dotio::initial_zoom for a fresh start. Each session owns its own world. `guide` is
/// what the guide remembers across the run's Dotio sessions (the launcher's), or a fresh one
/// when null.
std::unique_ptr<Session> create_session(std::uint32_t seed, std::size_t difficulty,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide = {});
/// Creates a Dotio session that runs with `balance`, such as a person's balance file
/// (dotio/presentation/balance_file.h); throws std::invalid_argument when dotio::validate()
/// rejects it. `own_scene` says that the balance is a person's own rather than a built-in
/// difficulty's: a round on it does not count for the difficulty's record (Session::own_scene).
std::unique_ptr<Session> create_session(std::uint32_t seed, const Balance &balance, bool own_scene,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide = {});
} // namespace dotio
