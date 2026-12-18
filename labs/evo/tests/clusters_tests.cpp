#include "evo/application.h"
#include "evo/clusters.h"
#include "evo/open_world.h"

#include "test_worlds.h"

#include <kinetra/simulation/math.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

// The groups of creatures and the jump between them (#631), on the release's open world.

namespace {

/// Which group each creature of `world` is in, by its place in World::creatures(): the group
/// whose box holds it and whose count it adds to, found again by brute force over the reach.
std::vector<std::size_t> group_of(const evo::World &world,
                                  const std::vector<evo::CreatureCluster> &clusters) {
    const auto &creatures = world.creatures();
    const float reach = evo::cluster_reach(world.settings());
    // A flood over every pair within the reach, labelled by its first creature.
    std::vector<std::size_t> flood(creatures.size(), creatures.size());
    for (std::size_t start = 0; start < creatures.size(); ++start) {
        if (flood[start] != creatures.size())
            continue;
        flood[start] = start;
        std::vector<std::size_t> open{start};
        while (!open.empty()) {
            const auto at = open.back();
            open.pop_back();
            for (std::size_t other = 0; other < creatures.size(); ++other)
                if (flood[other] == creatures.size() &&
                    kinetra::distance(creatures[at].position, creatures[other].position) <= reach) {
                    flood[other] = start;
                    open.push_back(other);
                }
        }
    }
    // The flood's groups by size, as the clusters come: largest first, ties by first creature.
    std::vector<std::size_t> sizes(creatures.size(), 0);
    for (const auto label : flood)
        ++sizes[label];
    std::vector<std::size_t> firsts;
    for (std::size_t label = 0; label < creatures.size(); ++label)
        if (sizes[label] > 0)
            firsts.push_back(label);
    std::stable_sort(firsts.begin(), firsts.end(),
                     [&](std::size_t a, std::size_t b) { return sizes[a] > sizes[b]; });
    REQUIRE(firsts.size() == clusters.size());
    std::vector<std::size_t> place(creatures.size());
    for (std::size_t at = 0; at < firsts.size(); ++at)
        place[firsts[at]] = at;
    std::vector<std::size_t> result;
    for (const auto label : flood)
        result.push_back(place[label]);
    return result;
}

kinetra::Camera2D release_camera() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    return camera;
}

} // namespace

TEST_CASE("the groups of the release world are its creatures within two sense reaches, by tribe") {
    const auto world = evo::stored_open_world();
    const auto clusters = evo::creature_clusters(world);
    REQUIRE_FALSE(clusters.empty());
    const auto groups = group_of(world, clusters);
    std::vector<std::size_t> counted(clusters.size(), 0), hunters(clusters.size(), 0);
    std::vector<std::vector<std::size_t>> tribes(clusters.size());
    const auto &creatures = world.creatures();
    for (std::size_t index = 0; index < creatures.size(); ++index) {
        const auto group = groups[index];
        ++counted[group];
        const auto &box = clusters[group].bounds;
        CHECK(box.min.x <= creatures[index].position.x);
        CHECK(box.max.y >= creatures[index].position.y);
        if (creatures[index].role == evo::Role::hunter) {
            ++hunters[group];
            continue;
        }
        if (tribes[group].size() <= creatures[index].tribe)
            tribes[group].resize(std::size_t{creatures[index].tribe} + 1);
        ++tribes[group][creatures[index].tribe];
    }
    std::size_t total = 0;
    for (std::size_t at = 0; at < clusters.size(); ++at) {
        CAPTURE(at);
        const auto &cluster = clusters[at];
        CHECK(cluster.count == counted[at]);
        CHECK(cluster.hunters == hunters[at]);
        CHECK(cluster.tribes == tribes[at]);
        CHECK(std::accumulate(cluster.tribes.begin(), cluster.tribes.end(), cluster.hunters) ==
              cluster.count);
        for (const auto members : cluster.tribes)
            CHECK(members <= cluster.tribes[cluster.tribe]);
        if (at > 0)
            CHECK(clusters[at - 1].count >= cluster.count);
        total += cluster.count;
    }
    CHECK(total == creatures.size());
    // The release world's population lives in more than one group: the open world spreads it.
    CHECK(clusters.size() > 1);
}

TEST_CASE("the application finds the groups once a simulated second, and on restart") {
    evo::Application application(evo::stored_open_world());
    auto camera = release_camera();
    CHECK(application.clusters().empty());
    application.advance(0, {}, camera);
    const auto first = application.clusters();
    REQUIRE_FALSE(first.empty());
    CHECK(first.front().center == evo::creature_clusters(application.world()).front().center);
    // Half a second on: the creatures moved, the groups are still those of the start.
    application.advance(0.5, {}, camera);
    REQUIRE(application.ticks_run() > 0);
    CHECK(application.clusters().front().center == first.front().center);
    CHECK(evo::creature_clusters(application.world()).front().center != first.front().center);
    // Past the second: found again.
    application.advance(0.6, {}, camera);
    CHECK(application.clusters().front().center ==
          evo::creature_clusters(application.world()).front().center);
    application.restart();
    CHECK(application.clusters().empty());
}

TEST_CASE("a jump ends a follow and centers on each group in turn, largest first, and the map's point wins") {
    evo::Application application(evo::stored_open_world());
    auto camera = release_camera();
    application.time().set_paused(true);
    application.advance(0, {}, camera);
    const auto clusters = application.clusters();
    REQUIRE(clusters.size() > 1);
    application.follow(application.world().creatures().back().id);
    application.advance(0, {}, camera);
    REQUIRE(application.camera_locked());

    evo::Commands jump;
    jump.next_cluster = true;
    for (std::size_t round = 0; round <= clusters.size(); ++round) {
        application.advance(0, jump, camera);
        CHECK_FALSE(application.camera_locked());
        CHECK(camera.position == clusters[round % clusters.size()].center);
    }
    // The map's point, in the same frame as a jump.
    evo::Commands look;
    look.look_at = kinetra::Vec2{120, -40};
    look.next_cluster = true;
    application.advance(0, look, camera);
    CHECK(camera.position == kinetra::Vec2{120, -40});
    // The jump after it goes on where the walk stood.
    application.advance(0, jump, camera);
    CHECK(camera.position == clusters[(clusters.size() + 1) % clusters.size()].center);
}

TEST_CASE("finding the groups once a second changes nothing in the world") {
    // The application against a twin world that runs the same ticks and is explored by the same
    // view in the same order, without an application and so without groups.
    evo::Application application(evo::stored_open_world());
    auto twin = evo::stored_open_world();
    auto camera = release_camera();
    application.advance(0, {}, camera);
    twin.explore(evo::camera_view(camera));
    std::size_t found = 0;
    for (int frame = 0; frame < 200; ++frame) {
        const auto before =
            application.clusters().empty() ? kinetra::Vec2{} : application.clusters().front().center;
        application.advance(1.0 / 60, {}, camera);
        for (std::uint64_t tick = 0; tick < application.ticks_run(); ++tick)
            twin.tick();
        twin.explore(evo::camera_view(camera));
        if (!application.clusters().empty() && application.clusters().front().center != before)
            ++found;
        REQUIRE(evo::testing::pulse(application.world()) == evo::testing::pulse(twin));
    }
    // Over three simulated seconds the groups were found again at least twice.
    CHECK(found >= 2);
    CHECK(evo::testing::stored(application.world()) == evo::testing::stored(twin));
}
