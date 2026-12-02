#pragma once
// The trails of the AIDS layer, as Dotio's dotio/debug/trails.h. Presentation only: the
// simulation never reads them.

#include "demo/world/motion_aids.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/trail.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace demo {
class Simulation;

/// The trails of the AIDS layer: where each aided body was drawn in the last few simulated
/// seconds, in world units. A trail is kept by the home of its agent, or as the player's,
/// which identifies the body across renumbering; find() looks it up by the body id it had in
/// the last update().
class AidTrails {
  public:
    /// Trails that keep `seconds` of simulated time.
    explicit AidTrails(double seconds) : seconds_(seconds) {}

    /// Adds where each body that `aids` names is drawn at simulated `time` to its trail,
    /// keeping the trail it had, and forgets every other trail; with AidedBodies::none it
    /// forgets them all. AidedBodies::all names every awake agent of `simulation` and the
    /// player, AidedBodies::selected the selected agent. `drawn` gives where a body id is
    /// drawn in this frame. A trail's time never goes back: a `time` before its last point
    /// adds the point at that last time.
    void update(AidedBodies aids, const Simulation &simulation, double time,
                const std::function<kinetra::Vec2(std::size_t)> &drawn);
    /// The trail of body `id` as of the last update(), or null when it has none. Valid until
    /// the next update().
    const kinetra::Trail *find(std::size_t id) const;

  private:
    /// A trail with the home of its agent, or none for the player, and the body id it had in
    /// the last update().
    struct Kept {
        std::optional<kinetra::Vec2> home;
        std::size_t body{};
        kinetra::Trail trail;
    };
    double seconds_;
    std::vector<Kept> trails_;
};

} // namespace demo
