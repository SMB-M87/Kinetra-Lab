#pragma once

#include "evo/world.h"
#include "kinetra_lab/session.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace evo {
class Application;

/// An Evo session that also shows the application it runs, for tools and tests that read
/// the meadow between two frames.
class Session : public kinetra_lab::Session {
  public:
    /// The application this session advances and draws; it lives as long as the session.
    virtual Application &application() = 0;
};

/// Creates a session that runs a meadow of `settings` for `seed` from `founders` and draws it: creatures
/// in their tribe's color, food, rocks, the statistics, a graph of the population, and the
/// brain of a creature that was clicked. The first frame fits the camera to the meadow.
/// Throws as evo::World does.
std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings = {});
/// Creates the same session for `world` as it stands, such as World::restored() gave: it goes
/// on from the world's tick.
std::unique_ptr<Session> create_session(World world);

} // namespace evo
