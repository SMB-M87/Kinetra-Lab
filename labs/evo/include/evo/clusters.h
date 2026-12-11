#pragma once
// The groups of creatures in a world (#631): who lives near whom, so that a camera or the map
// finds them again in an open world that has no edge.

#include "evo/world.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace evo {

/// How far apart two creatures of one group may be, in sense reaches: two, so that two
/// creatures that could each sense a third between them stay one group.
inline constexpr float cluster_reach_senses = 2;

/// The reach that joins two creatures into one group, in world units:
/// cluster_reach_senses times a creature's sense reach, (1 + sense radii) body radii.
float cluster_reach(const WorldSettings &settings);

/// One group of living creatures: every creature joined to another of it by a chain of
/// creatures, each within cluster_reach() of the next (kinetra::proximity_clusters()).
struct CreatureCluster {
    /// Where its creatures are on average, and the box around them, in world units.
    kinetra::Vec2 center{};
    kinetra::Aabb bounds{};
    /// Its creatures, hunters included; at least one.
    std::size_t count{};
    /// Its grazers per tribe, indexed by tribe, as long as its largest tribe needs; and its
    /// hunters, all tribes together, as the census counts them.
    std::vector<std::size_t> tribes;
    std::size_t hunters{};
    /// The tribe with the most grazers in it, the lowest of a tie; meaningless while
    /// `tribes` is empty (only hunters).
    std::uint8_t tribe{};
};

/// The groups of `world`'s living creatures, largest first; among groups of the same size,
/// the one with the creature that comes first in World::creatures() first. Empty for an empty
/// world. Reads the world and changes nothing in it.
std::vector<CreatureCluster> creature_clusters(const World &world);

} // namespace evo
