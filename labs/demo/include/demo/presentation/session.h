#pragma once
#include "demo/scenario.h"
#include "kinetra_lab/session.h"
#include <cstdint>
#include <kinetra/runtime/ui/hints.h>
#include <kinetra/view/ui/explain.h>
#include <memory>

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
    /// What the last frame showed, for explain mode: every element and world object with the
    /// id of its card. A test requires that each id is among cards().
    virtual const kinetra::ui::ExplainRegistry &explained() const = 0;
    /// Every explain card of Demo, from the card blocks of labs/demo/README.md.
    virtual const kinetra::ui::CardCatalog &cards() const = 0;
};

/// What the first-start helper (the tour and the hints) remembers across the sessions of one
/// run: each scene starts a new session, so the owner of the run (the launcher) keeps this and
/// hands it to every session. Kept for the run only, until SMB-M87/Kinetra-Lab#475 can store it.
struct GuideMemory {
    /// Whether the tour still starts by itself, in Learn's first scene: until it has started once,
    /// or ended (Skip or DONE) after `?` started it in another scene.
    bool tour_due{true};
    /// The hints that went this run: done, dismissed, or skipped with the tour.
    kinetra::ui::HintState hints{};
};

/// Creates a Demo session for `scenario`. The streamed terrain starts with `count` agents
/// and uses `seed` for terrain and population. The caller sets the camera's initial zoom.
/// The session reads and updates `guide`, a fresh one when none is given.
std::unique_ptr<Session> create_session(int count, std::uint32_t seed, Scenario scenario = Scenario::terrain,
                                        std::shared_ptr<GuideMemory> guide = {});
} // namespace demo
