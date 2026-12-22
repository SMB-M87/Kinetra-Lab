#include "skatepark/surroundings.h"

#include "skatepark/pieces.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <random>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;

struct Ring {
    float away, strays;
    int each_side;
};

constexpr std::array tree_rings{Ring{35, 4, 11}, Ring{62, 9, 8}, Ring{182, 5, 8}};
constexpr Ring house_ring{166, 4, 4};
static_assert(tree_rings.front().away - tree_rings.front().strays > land_slopes_out);

constexpr float least_tree = 8, most_tree = 13, least_crown = 0.24f, most_crown = 0.32f;
constexpr float slender_share = 0.25f, slender_crown = 0.13f;
constexpr float least_house = 14, most_house = 24, house_depth = 6, storey = 3;
constexpr int fewest_storeys = 3, more_storeys = 5;
constexpr unsigned seed = 262;

template <class Place>
void around(const kinetra::Aabb &park, const Ring &ring, std::mt19937 &random, Place place) {
    const auto box = park.expanded({ring.away, ring.away});
    const std::array corners{box.min, Vec2{box.max.x, box.min.y}, box.max, Vec2{box.min.x, box.max.y}};
    for (int side = 0; side < 4; ++side) {
        const auto from = corners[static_cast<std::size_t>(side)],
                   to = corners[static_cast<std::size_t>((side + 1) % 4)];
        for (int step = 0; step < ring.each_side; ++step) {
            const float share = (static_cast<float>(step) + 0.5f) / static_cast<float>(ring.each_side);
            const float x = kinetra::uniform_signed_unit(random) * ring.strays;
            const float y = kinetra::uniform_signed_unit(random) * ring.strays;
            place(kinetra::lerp(from, to, share) + Vec2{x, y}, side);
        }
    }
}

}

Surroundings surroundings(const Park &park) {
    const auto extent = park_extent(park);
    std::mt19937 random(seed);
    Surroundings found;
    for (std::size_t which = 0; which < tree_rings.size(); ++which)
        around(extent, tree_rings[which], random, [&](Vec2 at, int) {
            const float height = kinetra::uniform_between(random, least_tree, most_tree);
            const float crown = kinetra::uniform_between(random, least_crown, most_crown);
            const bool slender = kinetra::uniform_unit(random) < slender_share;
            found.trees.push_back({.foot = kinetra::at_height(at, -land_below),
                                   .height = height,
                                   .crown = height * (slender ? slender_crown : crown),
                                   .slender = slender,
                                   .ring = static_cast<int>(which)});
        });
    around(extent, house_ring, random, [&](Vec2 at, int side) {
        const float length = kinetra::uniform_between(random, least_house, most_house);
        const int storeys = fewest_storeys + kinetra::uniform_index(random, more_storeys);
        const Vec3 half{length, house_depth, storey * static_cast<float>(storeys) / 2};
        found.houses.push_back(
            {.pose = {kinetra::at_height(at, half.z - land_below),
                      kinetra::rotation_between({1, 0, 0}, kinetra::at_height(heading(2 * side), 0))},
             .half = half});
    });
    return found;
}

std::vector<kinetra::Solid> solids(const Surroundings &around) {
    std::vector<kinetra::Solid> found;
    for (const auto &tree : around.trees)
        found.push_back(
            kinetra::tube_between(tree.foot, tree.foot + Vec3{0, 0, tree.trunk()}, tree.trunk_radius()));
    for (const auto &house : around.houses)
        found.emplace_back(kinetra::box_block(house.half), house.pose);
    return found;
}

}
