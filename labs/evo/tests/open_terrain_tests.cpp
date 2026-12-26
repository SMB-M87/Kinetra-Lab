#include "evo/open_terrain.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <limits>
#include <set>
#include <utility>
#include <vector>

using kinetra::Aabb;

namespace {
constexpr float tile = evo::OpenTerrain::tile_size;

std::vector<const evo::OpenTile *> looked_at(evo::TerrainLook &look, const evo::OpenTerrain &terrain,
                                             Aabb area) {
    std::vector<const evo::OpenTile *> tiles;
    look.each(terrain, area, [&](const evo::OpenTile &seen) { tiles.push_back(&seen); });
    return tiles;
}

bool same_ground(const evo::OpenTile &one, const evo::OpenTile &other) {
    return one.area.min == other.area.min && one.area.max == other.area.max &&
           one.rock.position == other.rock.position && one.rock.radius == other.rock.radius &&
           one.shaded == other.shaded &&
           std::ranges::equal(one.walls(), other.walls(), [](const Aabb &wall, const Aabb &same) {
               return wall.min == same.min && wall.max == same.max;
           });
}
}

TEST_CASE("a look at ground nobody revealed shows what revealing it would bring") {
    for (const bool with_regions : {false, true}) {
        CAPTURE(with_regions);
        const evo::OpenTerrain untouched(17, 1, 1.2f, 3, with_regions);
        evo::OpenTerrain revealed(17, 1, 1.2f, 3, with_regions);
        const Aabb area{{-170, -70}, {60, 170}};
        revealed.reveal(area);
        evo::TerrainLook look;
        const auto seen = looked_at(look, untouched, area);
        CHECK(seen.size() == revealed.size());
        std::size_t rocks = 0, walls = 0;
        for (const auto *ground : seen) {
            const auto *expected = revealed.at(ground->area.center());
            REQUIRE(expected != nullptr);
            CHECK(same_ground(*ground, *expected));
            rocks += ground->rock.radius > 0;
            walls += ground->wall_count;
        }
        CHECK(rocks > 10);
        CHECK((walls > 10) == with_regions);
        CHECK(untouched.size() == 0);
    }
}

TEST_CASE("a look shows a revealed tile itself and keeps only the ones nobody revealed") {
    evo::OpenTerrain terrain(17, 1, 1.2f, 3);
    terrain.explore(Aabb{{1, 1}, {2, 2}});
    evo::TerrainLook look;
    const Aabb area{{-tile + 1, 1}, {2 * tile - 1, 2}};
    const auto seen = looked_at(look, terrain, area);
    REQUIRE(seen.size() == 3);
    CHECK(seen[1] == terrain.at({1, 1}));
    CHECK(seen[1]->explored);
    CHECK_FALSE(seen[0]->explored);
    CHECK(look.kept() == 2);
    CHECK(looked_at(look, terrain, area) == seen);

    terrain.reveal(area);
    const auto later = looked_at(look, terrain, area);
    REQUIRE(later.size() == 3);
    for (std::size_t i = 0; i < later.size(); ++i) {
        CHECK(later[i] == terrain.at(later[i]->area.center()));
        CHECK(same_ground(*later[i], *seen[i]));
    }
}

TEST_CASE("from above a look shows the uncovered land, and the whole land only when asked for it (#647)") {
    evo::OpenTerrain terrain(17, 1, 1.2f, 3);
    terrain.explore(Aabb{{1, 1}, {2, 2}});
    evo::TerrainLook look;
    const Aabb area{{-tile + 1, 1}, {2 * tile - 1, 2}};
    const auto from_above = [&] {
        std::vector<const evo::OpenTile *> tiles;
        look.each_from_above(terrain, area, [&](const evo::OpenTile &seen) { tiles.push_back(&seen); });
        return tiles;
    };
    CHECK(from_above() == std::vector{terrain.at({1, 1})});
    look.show_whole_land();
    CHECK(from_above() == looked_at(look, terrain, area));
    CHECK(from_above().size() == 3);
    CHECK(terrain.size() == 1);
}

TEST_CASE("a look never mixes the ground of two worlds") {
    const Aabb area{{-100, -100}, {100, 100}};
    const evo::OpenTerrain first(17, 1, 1.2f, 3), second(18, 1, 1.2f, 3), large(17, 1, 1.2f, 3, true),
        bare(17, 1, 0, 0), same(17, 1, 1.2f, 3);
    evo::TerrainLook shared;
    for (const auto *terrain : {&first, &second, &large, &bare, &same}) {
        evo::TerrainLook own;
        const auto seen = looked_at(shared, *terrain, area), expected = looked_at(own, *terrain, area);
        REQUIRE(seen.size() == expected.size());
        for (std::size_t i = 0; i < seen.size(); ++i)
            CHECK(same_ground(*seen[i], *expected[i]));
    }
}

TEST_CASE("a look that wanders far keeps the ground in view and forgets the rest") {
    const evo::OpenTerrain terrain(17, 1, 1.2f, 3);
    evo::TerrainLook look;
    const auto around = [](float x) { return Aabb{{x - 300, -300}, {x + 300, 300}}; };
    std::size_t most = 0;
    for (float x = 0; x < 20'000; x += 150) {
        const auto seen = looked_at(look, terrain, around(x));
        CHECK(looked_at(look, terrain, around(x)) == seen);
        most = std::max(most, look.kept());
        CHECK(look.kept() >= seen.size());
    }
    CHECK(most <= evo::TerrainLook::kept_tiles + 400);
    CHECK(terrain.size() == 0);
}

TEST_CASE("a look at no place, a place without end or the edge of the world stays small") {
    const evo::OpenTerrain terrain(17, 1, 1.2f, 3);
    evo::TerrainLook look;
    constexpr float nothing = std::numeric_limits<float>::quiet_NaN(),
                    endless = std::numeric_limits<float>::infinity();
    CHECK(looked_at(look, terrain, {{nothing, 0}, {1, 1}}).empty());
    CHECK(looked_at(look, terrain, {{0, 0}, {1, endless}}).empty());
    const auto widest = static_cast<std::size_t>(2 * evo::TerrainLook::farthest / tile) + 1;
    CHECK(looked_at(look, terrain, {{-1e9f, -1e9f}, {1e9f, 1e9f}}).size() <= widest * widest);
    constexpr float edge = evo::OpenTerrain::coordinate_limit;
    const Aabb corner{{edge - 1, edge - 1}, {edge + 100, edge + 100}};
    evo::OpenTerrain revealed(17, 1, 1.2f, 3);
    revealed.reveal(corner);
    CHECK(looked_at(look, terrain, corner).size() == revealed.size());
}

TEST_CASE("looking at the ground around a world changes neither the world nor its run") {
    for (const auto habitat : {evo::Habitat::open, evo::Habitat::regions})
        for (const bool flow : {false, true}) {
            if (flow && habitat == evo::Habitat::regions)
                continue;
            CAPTURE(evo::habitat_name(habitat));
            CAPTURE(flow);
            evo::WorldSettings settings;
            settings.habitat = habitat;
            settings.ecology = flow ? evo::Ecology::flow : evo::Ecology::pieces;
            settings.founders = 12;
            const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0}};
            evo::World looked(settings, 7, founders), left(settings, 7, founders);
            evo::TerrainLook look;
            std::set<std::pair<float, float>> unrevealed;
            for (int second = 0; second < 5; ++second) {
                const auto *terrain = looked.open_terrain();
                REQUIRE(terrain != nullptr);
                const auto tiles = terrain->revealed();
                look.each(*terrain, {{-400, -400}, {400, 400}}, [&](const evo::OpenTile &seen) {
                    if (!terrain->at(seen.area.center()))
                        unrevealed.emplace(seen.area.min.x, seen.area.min.y);
                });
                CHECK(terrain->revealed() == tiles);
                CHECK(looked.fingerprint() == left.fingerprint());
                CHECK(evo::testing::stored(looked) == evo::testing::stored(left));
                evo::testing::run(looked, 60);
                evo::testing::run(left, 60);
            }
            CHECK(looked.fingerprint() == left.fingerprint());
            CHECK(evo::testing::stored(looked) == evo::testing::stored(left));
            CHECK(unrevealed.size() > 400);
        }
}
