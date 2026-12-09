#pragma once

#include "evo/lessons.h"
#include "evo/senses.h"

#include <cstdint>

namespace evo::school {

/// Dotio's difficulties, as the school names them; the school's public headers keep Dotio's
/// own out.
enum class DotioDifficulty { easy, medium, hard };

/// One game of the Dotio lab to watch.
struct DotioCourse {
    /// Seed of Dotio's world.
    std::uint32_t seed{1};
    /// Simulated seconds to watch, positive.
    double seconds{60};
    /// The difficulty Dotio's session runs at.
    DotioDifficulty difficulty{DotioDifficulty::medium};
    /// Factors of the difficulty's movement and of its limit of enemies awake at once,
    /// positive; one keeps the difficulty's own. The limit is rounded to a whole number, and
    /// the movement kept within what Dotio accepts.
    float speed{1}, enemies{1};
};

/// Watches the enemies of a Dotio game at its course's difficulty from outside and returns what
/// they did as lessons, as watch_demo() does for Demo's agents: ten times per simulated
/// second, for every enemy that is awake, what a creature in its place would sense and the
/// velocity change it then made over the next tenth of a second, in its own frame, as a share
/// of the largest change its AI state allows.
///
/// The player takes no input and stands where it spawned. An enemy's attractor is the next
/// waypoint of its route; without a route, the player while it sees it, and nothing while it
/// wanders out of sight. Its neighbors are the other enemies and the player, its obstacles
/// the wall cells within its reach. Dotio's legacy coordinates, with +Y down the screen, are
/// mirrored into the lab's, so left stays left. Crates are not sensed.
///
/// Dotio is only read through its public headless interface and runs as a session without
/// input does. Throws std::invalid_argument for nonpositive seconds.
Lessons watch_dotio(const DotioCourse &course, SenseRange range = {});

/// The tribe of the founders that went to school at Dotio, and at Demo.
inline constexpr std::uint8_t demo_tribe = 0, dotio_tribe = 1;

} // namespace evo::school
