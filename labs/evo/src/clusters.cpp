#include "evo/clusters.h"

#include <kinetra/simulation/clusters.h>

#include <algorithm>
#include <iterator>

namespace evo {

float cluster_reach(const WorldSettings &settings) {
    return cluster_reach_senses * (1 + settings.sense.radii) * settings.creature_radius;
}

std::vector<CreatureCluster> creature_clusters(const World &world) {
    const auto &creatures = world.creatures();
    std::vector<kinetra::Vec2> points;
    points.reserve(creatures.size());
    for (const auto &creature : creatures)
        points.push_back(creature.position);
    const auto found = kinetra::proximity_clusters(points, cluster_reach(world.settings()));

    std::vector<CreatureCluster> result;
    result.reserve(found.clusters.size());
    for (const auto &cluster : found.clusters)
        result.push_back({cluster.center, cluster.bounds, cluster.count, {}, 0, 0});
    for (std::size_t index = 0; index < creatures.size(); ++index) {
        const auto &creature = creatures[index];
        auto &cluster = result[found.labels[index]];
        if (creature.role == Role::hunter) {
            ++cluster.hunters;
            continue;
        }
        if (cluster.tribes.size() <= creature.tribe)
            cluster.tribes.resize(std::size_t{creature.tribe} + 1);
        ++cluster.tribes[creature.tribe];
    }
    for (auto &cluster : result) {
        // max_element keeps the first of equals: the lowest tribe wins a tie.
        const auto largest = std::max_element(cluster.tribes.begin(), cluster.tribes.end());
        if (largest != cluster.tribes.end())
            cluster.tribe = static_cast<std::uint8_t>(std::distance(cluster.tribes.begin(), largest));
    }
    return result;
}

} // namespace evo
