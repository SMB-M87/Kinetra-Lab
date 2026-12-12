#pragma once
#include "demo/scenario.h"
#include "demo/world/scene_layout.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <cstdint>
#include <memory>
#include <string>

namespace demo {
/// Initial agents of a Demo started without an --agents option.
inline constexpr int default_agent_count = 48;
class Application;

/// A Demo session that also shows the application it runs.
///
/// Input alone cannot tell a tool where an agent is. A tool that clicks on one, such as the
/// capture tool's tour, reads the simulation here and answers with ordinary input.
class Session : public kinetra_lab::Session {
  public:
    /// The application this session advances and draws; it lives as long as the session.
    /// For reading between two advance() calls.
    virtual const Application &application() const = 0;
};

/// What the first-start helper (the tour and the hints) remembers across the sessions of one
/// run: each scene starts a new session, so the launcher keeps this and hands it to every
/// session. The tour starts by itself in Learn's first scene while it is due.
using GuideMemory = kinetra_lab::GuideMemory;

/// Creates a Demo session for `scenario`. The streamed terrain starts with `count` agents
/// and uses `seed` for terrain and population. The caller sets the camera's initial zoom.
/// The session reads and updates `guide`, a fresh one when none is given.
std::unique_ptr<Session> create_session(int count, std::uint32_t seed, Scenario scenario = Scenario::terrain,
                                        std::shared_ptr<GuideMemory> guide = {});
/// Creates a Demo session for a scene file's `layout` (demo::read_scene()), shown as `name`
/// in the title and the HUD; a roam script draws its points from `seed`. Throws what
/// Simulation's constructor of a layout throws.
std::unique_ptr<Session> create_session(std::uint32_t seed, const SceneLayout &layout, std::string name,
                                        std::shared_ptr<GuideMemory> guide = {});
} // namespace demo
