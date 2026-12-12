#pragma once

#include "evo/world.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace evo {
class Application;

/// An Evo session that also shows the application it runs, for tools and tests that read
/// the meadow between two frames.
class Session : public kinetra_lab::Session {
  public:
    /// The application this session advances and draws; it lives as long as the session.
    virtual Application &application() = 0;
    /// The card explain mode showed in the last frame, with the live values of a creature or a
    /// camp under the pointer (#629); nothing when it showed none.
    virtual const std::optional<kinetra::ui::ExplainCard> &shown_card() const = 0;
};

/// Creates a session that runs a meadow of `settings` for `seed` from `founders` and draws it: creatures
/// in their tribe's color, food, rocks, the statistics, a graph of the population, and the
/// brain of a creature that was clicked. The first frame fits the camera to the meadow.
/// Throws as evo::World does.
///
/// `guide` is what the explain guide remembers across the launcher's run (kinetra_lab::GuideMemory):
/// with it, the tour starts by itself the first time Evo starts in that run; without it, as in
/// tools and tests, the session keeps a memory of its own and only `?` starts the tour. Either
/// way the hint strip shows its hints until they are done or closed.
///
/// `hunter` is the founder the hand's HUNTERS releases copies of (Application::give_hunter_founder()):
/// with none, the tool is not offered.
std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings = {},
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr,
                                        std::optional<Founder> hunter = std::nullopt);
/// Creates the same session for `world` as it stands, such as World::restored() gave: it goes
/// on from the world's tick.
std::unique_ptr<Session> create_session(World world,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr,
                                        std::optional<Founder> hunter = std::nullopt);

} // namespace evo
