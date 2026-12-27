#include "evo/application.h"
#include "evo/picking.h"
#include "evo/regions.h"

#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/simulation/math3.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using kinetra::Aabb;
using kinetra::Camera2D;
using kinetra::SceneCamera;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr std::array windows{Vec2{1280, 800}, Vec2{390, 844}};

struct Place {
    std::string name;
    evo::World world;
    Vec2 middle;
};

evo::WorldSettings with_everything(evo::Habitat habitat) {
    evo::WorldSettings settings;
    settings.habitat = habitat;
    settings.tools = habitat == evo::Habitat::rift;
    settings.settling = !settings.tools;
    settings.material_per_second = 8;
    return settings;
}

std::vector<Place> places() {
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0}};
    std::vector<Place> all;
    const auto add = [&](const std::string &name, const evo::WorldSettings &settings, Vec2 middle) {
        evo::World world(settings, 7, founders);
        evo::testing::run(world, 120);
        all.push_back({name, std::move(world), middle});
    };
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::maze, evo::Habitat::rift,
                               evo::Habitat::open, evo::Habitat::river})
        add(std::string(evo::habitat_name(habitat)), with_everything(habitat), {});
    const auto large = with_everything(evo::Habitat::regions);
    add("start of the large world", large, {});
    add("maze of the large world", large, evo::region_place(evo::Region::maze).area.center());
    add("rift of the large world", large, evo::region_rift_gate().center());
    return all;
}

std::tuple<int, float, float> name_of(const evo::GroundSolid &solid) {
    return {static_cast<int>(solid.kind), solid.center.x, solid.center.y};
}

Camera2D camera_at(Vec2 middle, Vec2 window, float zoom) {
    Camera2D camera;
    camera.position = middle;
    camera.viewport = window;
    camera.pixels_per_unit = zoom;
    return camera;
}
}

TEST_CASE("the floor that a view shows is today's rectangle from above, and holds every corner when tilted") {
    for (const Vec2 window : windows)
        for (const float zoom : {2.7f, 8.5f, 44.f, 120.f})
            for (const auto &[name, view] : scene_views) {
                CAPTURE(name);
                CAPTURE(zoom);
                const SceneCamera eye{camera_at({30, -12}, window, zoom), view};
                const auto floor = evo::visible_floor(eye, 1), plain = evo::camera_view(eye.camera());
                if (view.mode == kinetra::ViewMode::flat) {
                    CHECK(floor.min == plain.min);
                    CHECK(floor.max == plain.max);
                    continue;
                }
                for (const Vec2 corner : {Vec2{}, Vec2{window.x, 0}, window, Vec2{0, window.y}})
                    for (const float height : {0.f, 1.f}) {
                        const Vec2 point = eye.ground(corner, height);
                        CHECK(floor.overlaps({point, point}));
                    }
            }
}

TEST_CASE("a tilted view of the whole world still ends at the farthest floor") {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        const SceneCamera eye{camera_at({500, 700}, {1280, 800}, 0.05f), view};
        const auto floor = evo::visible_floor(eye);
        const Vec2 reach{evo::farthest_floor, evo::farthest_floor};
        CHECK(floor.min.x >= 500 - reach.x);
        CHECK(floor.min.y >= 700 - reach.y);
        CHECK(floor.max.x <= 500 + reach.x);
        CHECK(floor.max.y <= 700 + reach.y);
    }
}

TEST_CASE("a creature is a low wide rim with higher, narrower layers, its spark and its eye on top") {
    const evo::WorldSettings settings;
    for (const float size : {evo::size_range[0], 1.f, evo::size_range[1]})
        for (const float elongation : {evo::elongation_range[0], evo::elongation_range[1]})
            for (std::uint32_t id = 0; id < 40; ++id) {
                evo::Creature creature;
                creature.id = id;
                creature.body.size = size;
                creature.body.elongation = elongation;
                const auto rise = evo::creature_rise(creature, settings);
                const std::array layers{rise.limb, rise.rim, rise.body, rise.hollow, rise.mark, rise.spark};
                for (std::size_t layer = 1; layer < layers.size(); ++layer)
                    CHECK(layers[layer].top() > layers[layer - 1].top());
                for (const auto &layer : layers)
                    CHECK(layer.base == 0);
                CHECK(rise.eye.top() > rise.spark.top());
                CHECK(rise.eye.base > rise.rim.top());
                CHECK(rise.eye.base < rise.body.top());
                CHECK(rise.top() == rise.eye.top());
                CHECK(rise.carried.base > rise.top());
                CHECK(rise.load.base > rise.carried.top() - 1e-4f);
                CHECK(rise.load.top() <= evo::tallest_solid(settings));
                const float radius = settings.creature_radius * size * evo::scale_of(creature.body).width;
                CHECK(rise.body.top() > 0.8f * radius);
                CHECK(rise.top() < 1.2f * radius + evo::solid_height::between_creatures *
                                                       evo::solid_height::creature_steps);
            }
}

TEST_CASE("creatures that stand against each other differ in height in every layer") {
    const evo::WorldSettings settings;
    for (std::uint32_t id = 1; id < 40; ++id) {
        evo::Creature one, next;
        one.id = id;
        next.id = id + 1;
        const auto rise = evo::creature_rise(one, settings), other = evo::creature_rise(next, settings);
        CHECK(std::abs(rise.rim.top() - other.rim.top()) > 0.003f);
        CHECK(std::abs(rise.body.top() - other.body.top()) > 0.003f);
        CHECK(std::abs(rise.eye.top() - other.eye.top()) > 0.003f);
    }
}

TEST_CASE("every kind of thing on the ground has its own height, below the tallest solid") {
    std::set<evo::GroundKind> kinds;
    std::set<float> tops;
    for (auto &[name, world, middle] : places()) {
        CAPTURE(name);
        evo::TerrainLook look;
        const float tallest = evo::tallest_solid(world.settings());
        const Aabb wide = Aabb{middle, middle}.expanded({200, 200});
        for (const auto &solid : evo::ground_solids(world, look, wide)) {
            CHECK(solid.rise.base == 0);
            CHECK(solid.rise.height > 0);
            CHECK(solid.rise.top() <= tallest);
            kinds.insert(solid.kind);
            if (solid.kind != evo::GroundKind::rock)
                tops.insert(solid.rise.top());
        }
    }
    CHECK(kinds.size() == 7);
    CHECK(tops.size() == 6);
}

TEST_CASE("water is no solid, and the walls that stand are") {
    for (auto &[name, world, middle] : places()) {
        CAPTURE(name);
        evo::TerrainLook look;
        const Aabb wide = Aabb{middle, middle}.expanded({200, 200});
        const auto solids = evo::ground_solids(world, look, wide);
        std::size_t walls = 0;
        for (const auto &solid : solids)
            if (solid.kind == evo::GroundKind::wall) {
                ++walls;
                if (const auto *river = world.river())
                    CHECK((solid.center.x < river->near_x || solid.center.x > river->far_x));
            }
        const auto stone = world.has_regions() ? evo::region_stone_walls(wide).size()
                           : world.river()     ? 0
                                               : world.walls().size();
        CHECK(walls == stone);
    }
}

TEST_CASE("every solid whose picture reaches into the window is found, also on ground nobody revealed") {
    for (auto &[name, world, middle] : places()) {
        const auto before = evo::testing::stored(world);
        evo::TerrainLook look;
        const auto far_around = evo::ground_solids(world, look, Aabb{middle, middle}.expanded({400, 400}));
        for (const Vec2 window : windows)
            for (const auto &[view_name, view] : tilted_views)
                for (const float zoom : {8.5f, 44.f}) {
                    CAPTURE(name);
                    CAPTURE(view_name);
                    CAPTURE(zoom);
                    CAPTURE(window.x);
                    const SceneCamera eye{camera_at(middle, window, zoom), view};
                    std::set<std::tuple<int, float, float>> found;
                    for (const auto &solid : evo::ground_solids(
                             world, look, evo::visible_floor(eye, evo::tallest_solid(world.settings()))))
                        found.insert(name_of(solid));
                    std::size_t seen = 0, unrevealed = 0;
                    for (const auto &solid : far_around) {
                        const Vec2 half = solid.half_extents;
                        const auto drawn = screen_bounds(eye, {solid.center - half, solid.center + half},
                                                         solid.rise.base, solid.rise.height);
                        if (!drawn || drawn->right() <= 0 || drawn->bottom() <= 0 ||
                            drawn->left() >= window.x || drawn->top() >= window.y)
                            continue;
                        ++seen;
                        if (world.open_terrain() && !world.open_terrain()->at(solid.center))
                            ++unrevealed;
                        CHECK(found.contains(name_of(solid)));
                    }
                    if (zoom > 10)
                        continue;
                    CHECK(seen > 0);
                    if (world.open_terrain())
                        CHECK(unrevealed > 0);
                }
        CHECK(evo::testing::stored(world) == before);
    }
}

TEST_CASE("the pixel on a solid's top finds that solid, or one that stands before it") {
    for (auto &[name, world, middle] : places())
        for (const auto &[view_name, view] : tilted_views) {
            CAPTURE(name);
            CAPTURE(view_name);
            evo::TerrainLook look;
            const SceneCamera eye{camera_at(middle, {1280, 800}, 14), view};
            const auto solids = evo::ground_solids(world, look, evo::visible_floor(eye, 2));
            kinetra::SolidPicker picker;
            for (const auto &solid : solids)
                evo::stand(picker, solid);
            REQUIRE(picker.size() == solids.size());
            std::size_t itself = 0, asked = 0;
            for (std::size_t i = 0; i < solids.size(); ++i) {
                const auto &solid = solids[i];
                const auto top = kinetra::at_height(solid.center, solid.rise.top() - 1e-4f);
                const auto pixel = eye.screen(top);
                if (!pixel || !in_window(eye.camera(), *pixel))
                    continue;
                ++asked;
                const auto picked = picker.nearest(eye, *pixel);
                REQUIRE(picked);
                itself += *picked == i;
                if (*picked != i)
                    CHECK(solids[*picked].rise.top() >= solid.rise.top());
            }
            CHECK(asked > 0);
            CHECK(10 * itself >= 8 * asked);
        }
}

TEST_CASE("a building stands on the floor, and what 2D draws north of it stands straight above it") {
    const auto world = evo::testing::industry();
    REQUIRE(world.camps().size() == 1);
    const auto &camp = world.camps()[0];
    REQUIRE(camp.mine);
    const auto parts = evo::camp_parts(world, evo::CampLook::standing);
    const auto above = evo::camp_parts(world, evo::CampLook::from_above);
    REQUIRE(parts.size() == above.size());
    const auto first = [&](evo::PartKind kind) {
        const auto found = std::ranges::find(parts, kind, &evo::CampPart::kind);
        REQUIRE(found != parts.end());
        return *found;
    };
    std::set<evo::PartKind> kinds;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        CHECK(parts[i].kind == above[i].kind);
        CHECK(parts[i].rise.base >= 0);
        CHECK(parts[i].rise.height > 0);
        CHECK(parts[i].rise.top() <= evo::tallest_solid(world.settings()));
        kinds.insert(parts[i].kind);
    }
    CHECK(kinds.size() == 20);
    const auto hut = first(evo::PartKind::hut), roof = first(evo::PartKind::roof);
    CHECK(hut.center == camp.huts[0]);
    CHECK(roof.center == hut.center);
    CHECK(roof.rise.base == doctest::Approx(hut.rise.top()));
    CHECK(roof.half_extents.y > hut.half_extents.y);
    const auto kiln = first(evo::PartKind::kiln), smoke = first(evo::PartKind::smoke);
    CHECK(smoke.center == kiln.center);
    CHECK(smoke.rise.base > kiln.rise.top());
    const auto mouth = first(evo::PartKind::kiln_mouth);
    CHECK(mouth.center.y - mouth.half_extents.y < kiln.center.y - kiln.half_extents.y);
    const auto mine = first(evo::PartKind::mine), post = first(evo::PartKind::post),
               beam = first(evo::PartKind::beam);
    CHECK(beam.center == mine.center);
    CHECK(post.rise.base == doctest::Approx(mine.rise.top()));
    CHECK(beam.rise.base == doctest::Approx(post.rise.top()));
}

TEST_CASE(
    "a store stands taller than a hut, with a door, a roof and a bar as long as its store is full (#580)") {
    const auto bare = evo::testing::storehouse();
    REQUIRE(bare.camps().size() == 1);
    REQUIRE(bare.camps()[0].store);
    const auto rules = bare.settings().stores;
    const auto full_share = [&](int wood, int stone, evo::CampLook look) {
        const auto world = evo::testing::with_stock(bare, wood, stone);
        float full = 0, empty = 0;
        for (const auto &part : evo::camp_parts(world, look)) {
            if (part.kind == evo::PartKind::store_full)
                full = 2 * part.half_extents.x;
            if (part.kind == evo::PartKind::store_empty)
                empty = 2 * part.half_extents.x;
        }
        REQUIRE(empty > 0);
        return full / empty;
    };
    for (const auto look : {evo::CampLook::from_above, evo::CampLook::standing}) {
        CHECK(full_share(0, 0, look) == 0);
        CHECK(full_share(rules.wood / 2, rules.stone / 2, look) == doctest::Approx(0.5).epsilon(0.05));
        CHECK(full_share(rules.wood, 0, look) == doctest::Approx(2. / 3).epsilon(0.05));
        CHECK(full_share(rules.wood, rules.stone, look) == doctest::Approx(1).epsilon(0.05));
    }
    auto crowded = bare.camps()[0];
    crowded.stock = {1000, 1000};
    CHECK(evo::store_share(crowded, rules) == 1);

    std::map<evo::PartKind, float> top;
    std::set<evo::PartKind> flat;
    const auto box = evo::store_box(*bare.camps()[0].store, bare.settings());
    for (const auto &part : evo::camp_parts(bare, evo::CampLook::standing)) {
        top[part.kind] = std::max(top[part.kind], part.rise.top());
        CHECK(part.rise.top() <= evo::tallest_solid(bare.settings()));
    }
    for (const auto &part : evo::camp_parts(bare, evo::CampLook::from_above)) {
        flat.insert(part.kind);
        if (part.kind < evo::PartKind::store || part.kind > evo::PartKind::store_full)
            continue;
        const Aabb covered{part.center - part.half_extents, part.center + part.half_extents};
        CHECK(covered.min.x >= box.min.x - 1e-4f);
        CHECK(covered.min.y >= box.min.y - 1e-4f);
        CHECK(covered.max.x <= box.max.x + 1e-4f);
        CHECK(covered.max.y <= box.max.y + 1e-4f);
    }
    CHECK(top.at(evo::PartKind::store) > top.at(evo::PartKind::hut));
    CHECK(top.at(evo::PartKind::store_roof) > top.at(evo::PartKind::roof));
    for (const auto kind : {evo::PartKind::store, evo::PartKind::store_roof, evo::PartKind::store_door,
                            evo::PartKind::store_empty}) {
        CHECK(top.contains(kind));
        CHECK(flat.contains(kind));
    }
}

TEST_CASE("a store counts no more of a material than it holds, and its bar fills from one end (#580)") {
    const auto bare = evo::testing::storehouse();
    REQUIRE(bare.camps()[0].store);
    const auto rules = bare.settings().stores;
    const auto share = [&](int wood, int stone) {
        auto camp = bare.camps()[0];
        camp.stock = {wood, stone};
        return evo::store_share(camp, rules);
    };
    CHECK(share(0, 0) == 0);
    CHECK(share(1, 0) == doctest::Approx(1. / 72));
    CHECK(share(1000, 0) == doctest::Approx(48. / 72));
    CHECK(share(0, 1000) == doctest::Approx(24. / 72));
    CHECK(share(48, 24) == 1);

    for (const auto look : {evo::CampLook::from_above, evo::CampLook::standing})
        for (const int wood : {1, 12, 48}) {
            CAPTURE(wood);
            const auto world = evo::testing::with_stock(bare, wood, 0);
            const auto parts = evo::camp_parts(world, look);
            const auto of = [&](evo::PartKind kind) {
                const auto found = std::ranges::find(parts, kind, &evo::CampPart::kind);
                REQUIRE(found != parts.end());
                return Aabb{found->center - found->half_extents, found->center + found->half_extents};
            };
            const auto empty = of(evo::PartKind::store_empty), full = of(evo::PartKind::store_full);
            const float unit = bare.settings().creature_radius;
            CHECK(std::abs(full.min.x - empty.min.x) < 0.1f * unit);
            CHECK(full.max.x < empty.max.x);
        }
}

TEST_CASE("a camp without a store shows none, however much it keeps (#580)") {
    const auto world = evo::testing::with_stock(evo::testing::industry(), 12, 6);
    REQUIRE_FALSE(world.camps()[0].store);
    for (const auto look : {evo::CampLook::from_above, evo::CampLook::standing})
        for (const auto &part : evo::camp_parts(world, look))
            CHECK((part.kind < evo::PartKind::store || part.kind > evo::PartKind::store_full));
}

TEST_CASE("things that overlap and look different never have equal tops") {
    const auto industry = evo::testing::industry(),
               storehouse = evo::testing::with_stock(evo::testing::storehouse(), 24, 12);
    struct Top {
        int looks;
        Aabb area;
        float height;
    };
    for (const auto *world : {&industry, &storehouse}) {
        evo::TerrainLook look;
        std::vector<Top> tops;
        for (const auto &part : evo::camp_parts(*world, evo::CampLook::standing))
            tops.push_back({static_cast<int>(part.kind),
                            {part.center - part.half_extents, part.center + part.half_extents},
                            part.rise.top()});
        for (const auto &solid : evo::ground_solids(*world, look, world->bounds()))
            tops.push_back({100 + static_cast<int>(solid.kind),
                            {solid.center - solid.half_extents, solid.center + solid.half_extents},
                            solid.rise.top()});
        std::size_t overlapping = 0;
        for (std::size_t one = 0; one < tops.size(); ++one)
            for (std::size_t other = one + 1; other < tops.size(); ++other) {
                if (tops[one].looks == tops[other].looks || !tops[one].area.overlaps(tops[other].area))
                    continue;
                ++overlapping;
                CAPTURE(tops[one].looks);
                CAPTURE(tops[other].looks);
                CHECK(std::abs(tops[one].height - tops[other].height) > 0.003f);
            }
        CHECK(overlapping > 10);
    }
}

namespace {
struct Top {
    std::string name, look;
    float height;
};

std::string look_of(evo::PartKind kind) {
    using enum evo::PartKind;
    if (kind == pile_wood || kind == pile_stone || kind == pile_metal)
        return "pile";
    return "part " + std::to_string(static_cast<int>(kind));
}

std::vector<Top> tops_of_things() {
    std::vector<Top> tops;
    std::set<std::pair<std::string, float>> seen;
    const auto add = [&](const std::string &name, float height) {
        if (seen.insert({name, height}).second)
            tops.push_back({name, name, height});
    };
    const auto add_all = [&](const evo::World &world, Aabb area) {
        for (const auto &part : evo::camp_parts(world, evo::CampLook::standing))
            add(look_of(part.kind), part.rise.top());
        evo::TerrainLook look;
        for (const auto &solid : evo::ground_solids(world, look, area))
            if (solid.kind != evo::GroundKind::rock)
                add("ground " + std::to_string(static_cast<int>(solid.kind)), solid.rise.top());
    };
    for (const auto &[name, world, middle] : places())
        add_all(world, Aabb{middle, middle}.expanded({200, 200}));
    const auto storehouse = evo::testing::with_stock(evo::testing::storehouse(), 24, 12);
    add_all(storehouse, storehouse.bounds());
    auto industry = evo::testing::industry();
    for (int tick = 0; tick < 60; ++tick) {
        add_all(industry, industry.bounds());
        industry.tick();
    }
    return tops;
}

std::vector<Top> tops_of_creature(float size, std::uint32_t id) {
    const evo::WorldSettings settings;
    evo::Creature creature;
    creature.id = id;
    creature.body.size = size;
    const auto rise = evo::creature_rise(creature, settings);
    const std::string who = " of creature " + std::to_string(id);
    std::vector<Top> tops;
    for (const auto &[layer, height] :
         {std::pair{"limb", rise.limb}, std::pair{"rim", rise.rim}, std::pair{"body", rise.body},
          std::pair{"dark core", rise.hollow}, std::pair{"mark", rise.mark}, std::pair{"spark", rise.spark},
          std::pair{"eye", rise.eye}, std::pair{"carried", rise.carried}, std::pair{"load", rise.load}})
        tops.push_back({layer + who, layer, height.top()});
    for (const auto &part : evo::cart_parts({}, {1, 0}, settings.creature_radius * size)) {
        const auto look = look_of(part.kind);
        tops.push_back({look + who, look, part.rise.top()});
    }
    return tops;
}

void check_apart(const std::vector<Top> &some, const std::vector<Top> &others, float least) {
    for (const auto &one : some)
        for (const auto &other : others) {
            if (one.look == other.look || std::abs(one.height - other.height) > least)
                continue;
            CAPTURE(one.name);
            CAPTURE(other.name);
            CHECK(std::abs(one.height - other.height) > least);
        }
}
}

TEST_CASE("no two kinds of things have equal tops, and no layer of a creature is as high as any of them") {
    const auto things = tops_of_things();
    std::set<std::string> looks;
    for (const auto &thing : things)
        looks.insert(thing.look);
    CHECK(looks.size() == 29);
    check_apart(things, things, 0.009f);
    std::vector<Top> first_size;
    for (std::uint32_t id = 0; id < evo::solid_height::creature_steps; ++id) {
        const auto tops = tops_of_creature(1, id);
        first_size.insert(first_size.end(), tops.begin(), tops.end());
        for (const float drifted_to_the_end : evo::size_range)
            check_apart(tops_of_creature(drifted_to_the_end, id), things, 0.0004f);
    }
    check_apart(first_size, things, 0.0009f);
    check_apart(first_size, first_size, 0.0009f);
}

TEST_CASE("no layer of a creature of the first size is exactly as high as a thing it can stand on") {
    auto world = evo::testing::industry();
    world.scatter_food(world.camps()[0].center);
    evo::TerrainLook look;
    std::set<std::pair<std::string, float>> things;
    for (const auto &part : evo::camp_parts(world, evo::CampLook::standing))
        if (part.rise.base == 0)
            things.insert({"part " + std::to_string(static_cast<int>(part.kind)), part.rise.top()});
    for (const auto &solid : evo::ground_solids(world, look, world.bounds()))
        things.insert({"ground " + std::to_string(static_cast<int>(solid.kind)), solid.rise.top()});
    CHECK(things.size() > 10);
    for (std::uint32_t id = 1; id <= 2 * evo::solid_height::creature_steps; ++id) {
        evo::Creature creature;
        creature.id = id;
        const auto rise = evo::creature_rise(creature, world.settings());
        const std::array layers{std::pair{"rim", rise.rim},          std::pair{"body", rise.body},
                                std::pair{"dark core", rise.hollow}, std::pair{"mark", rise.mark},
                                std::pair{"spark", rise.spark},      std::pair{"eye", rise.eye}};
        for (const auto &[layer, height] : layers)
            for (const auto &[thing, top] : things) {
                CAPTURE(id);
                CAPTURE(std::string(layer));
                CAPTURE(thing);
                CHECK(std::abs(height.top() - top) > 1e-5f);
            }
    }
}

TEST_CASE("the pixel on a creature's eye, back and rim finds that creature") {
    const auto settings = evo::testing::bare(6, 3);
    const auto brain = evo::testing::chaser();
    evo::Application application(3, {{brain, 0}, {brain, 0, evo::Role::hunter}}, settings);
    kinetra::Camera2D camera = camera_at({}, {1280, 800}, 40);
    application.advance(0, {}, camera);
    std::size_t hunters = 0, asked = 0;
    for (const auto &[name, view] : tilted_views)
        for (const auto &creature : application.world().creatures()) {
            CAPTURE(name);
            const auto shape = evo::creature_shape(application, creature);
            hunters += shape.hunter;
            const SceneCamera eye{camera_at(creature.position, {1280, 800}, 40), view};
            kinetra::SolidPicker picker;
            evo::stand(picker, shape);
            const Vec2 rim_edge = shape.spine.back() - shape.pose.facing * (0.95f * shape.outer());
            const std::array points{kinetra::at_height(shape.eye(), shape.rise.eye.top() - 1e-3f),
                                    kinetra::at_height(shape.spine[2], shape.rise.body.top() - 1e-3f),
                                    kinetra::at_height(rim_edge, shape.rise.rim.top() - 1e-3f)};
            for (const auto &point : points) {
                ++asked;
                CHECK(picker.nearest(eye, eye.screen(point).value()));
            }
            const Vec2 beside = shape.pose.position + Vec2{4 * (shape.outer() + shape.core), 0};
            CHECK_FALSE(picker.nearest(eye, eye.screen(kinetra::at_height(beside, 0)).value()));
        }
    CHECK(hunters > 0);
    CHECK(asked > 0);
}

TEST_CASE("at the closest zoom the eye stands above the tallest solid") {
    const float tallest = evo::tallest_solid({});
    for (const Vec2 window : windows) {
        const SceneCamera eye{camera_at({}, window, 120), kinetra::perspective_view};
        CHECK(eye.ray(window / 2).origin.z > tallest);
    }
}
