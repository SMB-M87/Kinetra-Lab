#include "evo/application.h"
#include "evo/hand_menu.h"
#include "evo/open_world.h"
#include "evo/overlays.h"
#include "evo/territories.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using evo::HandTool;
using evo::testing::bare;
using evo::testing::steady;
using evo::testing::stored;
using kinetra::Vec2;
using Standing = evo::World::Standing;

constexpr float body = 0.5f, slack = 0.01f;

evo::WorldSettings tireless(int grazers) {
    auto settings = bare(grazers, 0);
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e5f;
    settings.population_limit = grazers;
    settings.half_extents = {40, 40};
    return settings;
}

evo::World standing(const evo::WorldSettings &settings, const std::vector<Vec2> &places,
                    const evo::Brain &brain = steady(0, 0)) {
    evo::World world(settings, 3, std::vector<evo::Founder>{{brain, 0}});
    for (std::size_t creature = 0; creature < places.size(); ++creature)
        world = evo::testing::with_creature_at(world, creature, places[creature]);
    return world;
}

const evo::Creature &with_id(const evo::World &world, std::uint32_t id) {
    const auto found = std::ranges::find(world.creatures(), id, &evo::Creature::id);
    REQUIRE(found != world.creatures().end());
    return *found;
}

void check_stays(evo::World &world, std::uint32_t id, Vec2 place, Standing why) {
    CAPTURE(place.x);
    CAPTURE(place.y);
    const auto before = stored(world);
    CHECK(world.standing_for(with_id(world, id), place) == why);
    CHECK_FALSE(world.move_creature(id, place));
    CHECK(stored(world) == before);
}

evo::World again(const evo::World &world) {
    std::istringstream in(stored(world));
    return evo::World::restored(in, world.settings());
}

std::vector<Vec2> round_about(Vec2 center, float reach) {
    std::vector<Vec2> places;
    for (float up = -reach; up <= reach; up += 1)
        for (float right = -reach; right <= reach; right += 1)
            places.push_back(center + Vec2{right, up});
    return places;
}

std::optional<Vec2> free_place(const evo::World &world, const evo::Creature &creature, Vec2 near,
                               float reach) {
    const auto places = round_about(near, reach);
    const auto free = std::ranges::find_if(
        places, [&](Vec2 at) { return world.standing_for(creature, at) == Standing::free; });
    return free == places.end() ? std::nullopt : std::optional{*free};
}
}

TEST_CASE("the hand puts a creature down where it can stand: at rest, with its energy, age and brain, and "
          "the run is touched (#694)") {
    auto world = standing(tireless(2), {{0, 0}, {20, 0}}, steady(1, 0));
    evo::testing::run(world, 30);
    const auto before = world.creatures()[0];
    REQUIRE(kinetra::length(before.velocity) > 0);
    REQUIRE_FALSE(world.tally().touched());
    const Vec2 place{-20, 12};
    REQUIRE(world.move_creature(before.id, place));
    const auto &after = world.creatures()[0];
    CHECK(after.id == before.id);
    CHECK(after.position == place);
    CHECK(after.velocity == Vec2{});
    CHECK(after.angular_velocity == 0);
    CHECK(after.action.forward == 0);
    CHECK(after.action.left == 0);
    CHECK(after.facing == before.facing);
    CHECK(after.energy == before.energy);
    CHECK(after.age == before.age);
    CHECK(world.tally().moved == 1);
    CHECK(world.tally().touched());
    evo::testing::run(world, 60);
    CHECK_MESSAGE(kinetra::distance(world.creatures()[0].position, place) > 0.5f, "it walks on from there");
    CHECK(kinetra::distance(world.creatures()[0].position, place) < 10);
}

TEST_CASE("a creature is not put in a rock, a wall, the water, another creature or outside the world, and "
          "a refused move changes nothing (#694)") {
    auto settings = tireless(2);
    settings.rocks = 3;
    auto world = standing(settings, {{0, 0}, {30, 30}});
    const auto id = world.creatures()[0].id;
    const auto other = world.creatures()[1].position;
    const auto rock = world.rocks()[0];
    const auto beside = kinetra::normalized(-rock.position);
    check_stays(world, id, rock.position + beside * (rock.radius + body - slack), Standing::blocked);
    check_stays(world, id, other + Vec2{2 * body - slack, 0}, Standing::taken);
    check_stays(world, id, {40 - body + slack, 0}, Standing::outside);
    check_stays(world, id, {std::numeric_limits<float>::quiet_NaN(), 0}, Standing::outside);
    check_stays(world, id, {0, std::numeric_limits<float>::infinity()}, Standing::outside);
    const auto dry = free_place(world, world.creatures()[0], {-25, -25}, 8);
    REQUIRE(dry);
    REQUIRE(world.start_flood(*dry));
    check_stays(world, id, *dry, Standing::flooded);
    CHECK_FALSE(world.move_creature(999, {5, 5}));
    CHECK(world.tally().moved == 0);
    CHECK_MESSAGE(world.standing_for(world.creatures()[0], Vec2{0.2f, 0}) == Standing::free,
                  "a creature does not stand in its own way");
    REQUIRE(world.move_creature(id, other + Vec2{2 * body + slack, 0}));

    settings.habitat = evo::Habitat::maze;
    auto maze = standing(settings, {});
    const auto wall = maze.walls()[0];
    check_stays(maze, maze.creatures()[0].id, wall.center(), Standing::blocked);
}

TEST_CASE("without bodies a creature may be put on another, as it may walk there (#694)") {
    auto settings = tireless(2);
    settings.bodies = false;
    auto world = standing(settings, {{0, 0}, {10, 0}});
    CHECK(world.move_creature(world.creatures()[0].id, {10, 0}));
}

TEST_CASE("in the open world a rock on ground nobody has seen refuses a creature before the ground is seen, "
          "and asking shows no ground (#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::open;
    settings.rocks = 3;
    auto world = standing(settings, {{0, 0}});
    auto seen = world;
    const kinetra::Aabb far{{400, 400}, {600, 600}};
    seen.explore(far);
    std::optional<evo::Neighbor> rock;
    seen.open_terrain()->each(far, [&](const evo::OpenTile &tile) {
        if (tile.rock.radius > 0)
            rock = tile.rock;
    });
    REQUIRE(rock);
    REQUIRE(world.open_terrain()->at(rock->position) == nullptr);
    const auto id = world.creatures()[0].id;
    const auto size = world.open_terrain()->size();
    check_stays(world, id, rock->position, Standing::blocked);
    check_stays(world, id, {1e6f, 0}, Standing::outside);
    CHECK(world.open_terrain()->size() == size);
    const Vec2 beside = rock->position + Vec2{rock->radius + body + slack, 0};
    REQUIRE(seen.standing_for(seen.creatures()[0], beside) == Standing::free);
    REQUIRE(world.move_creature(id, beside));
    CHECK(world.open_terrain()->at(beside) != nullptr);
    evo::testing::run(world, 5);
    CHECK(kinetra::distance(world.creatures()[0].position, rock->position) >= rock->radius + body - slack);
}

TEST_CASE("in the large world the river, a wall and the shut rift refuse a creature on both banks, and the "
          "far bank takes it (#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::regions;
    auto world = standing(settings, {});
    const auto id = world.creatures()[0].id;
    const auto river = evo::region_river();
    const auto rift = evo::region_place(evo::Region::rift).area;
    check_stays(world, id, {river.near_x + 0.2f, 0}, Standing::blocked);
    check_stays(world, id, {river.far_x - 0.2f, 0}, Standing::blocked);
    check_stays(world, id, rift.center(), Standing::blocked);
    const auto across = free_place(world, world.creatures()[0], river.stone_ground.center(), 4);
    REQUIRE(across);
    REQUIRE(world.move_creature(id, *across));
    evo::testing::run(world, 30);
    CHECK(kinetra::distance(world.creatures()[0].position, *across) < 1);
}

TEST_CASE("a moved run goes on tick for tick from a stored world, also from the tick of the move, and a "
          "world where nobody was moved does not name it (#694)") {
    auto world = evo::stored_open_world();
    CHECK(stored(world).find(" moved ") == std::string::npos);
    const auto creature = world.creatures()[3];
    const auto place = free_place(world, creature, world.camps()[0].center + Vec2{12, 0}, 5);
    REQUIRE(place);
    REQUIRE(world.move_creature(creature.id, *place));
    CHECK(stored(world).find(" moved 1") != std::string::npos);
    auto twin = again(world);
    CHECK(twin.tally().moved == 1);
    CHECK(twin.fingerprint() == world.fingerprint());
    evo::testing::run(world, 90);
    evo::testing::run(twin, 90);
    CHECK(twin.fingerprint() == world.fingerprint());
}

TEST_CASE("a loaded grazer keeps its load when it is moved, and lays it down at a camp it is put beside "
          "(#694)") {
    auto world = evo::testing::storehouse();
    const auto &creatures = world.creatures();
    const auto loaded = [](const evo::Creature &creature) {
        return creature.carried[0] + creature.carried[1] > 0;
    };
    for (int tick = 0; tick < 60 * 30 && std::ranges::none_of(creatures, loaded); ++tick)
        world.tick();
    const auto bearer = std::ranges::find_if(creatures, loaded);
    REQUIRE(bearer != creatures.end());
    const auto id = bearer->id;
    const auto carried = bearer->carried;
    const auto haul = bearer->haul;
    const auto camp = std::ranges::find(world.camps(), bearer->tribe, &evo::Camp::tribe);
    REQUIRE(camp != world.camps().end());
    const auto place = free_place(world, *bearer, world.bounds().center() * 2 - camp->center, 6);
    REQUIRE(place);
    REQUIRE(world.move_creature(id, *place));
    CHECK(with_id(world, id).carried == carried);
    CHECK(with_id(world, id).haul == haul);
    CHECK_FALSE(with_id(world, id).wears_road);
    evo::testing::run(world, 1);
    const auto goal = world.goal_of(with_id(world, id));
    REQUIRE(goal);
    CHECK(std::ranges::any_of(world.camps(), [&](const evo::Camp &each) { return each.center == *goal; }));
}

TEST_CASE("a trip to the far bank ends when the hand takes its walker: stone moved home by hand is no "
          "crossing (#694)") {
    const auto stone = static_cast<std::size_t>(evo::Material::stone);
    evo::World world(evo::river_settings(), 1, evo::graduate_founders(evo::stored_schools()));
    const auto bears = [&](const evo::Creature &creature) {
        return creature.wayfare.stone_across && creature.carried[stone] > 0 &&
               world.river()->across(creature.position);
    };
    while (world.seconds() < 600 && std::ranges::none_of(world.creatures(), bears))
        world.tick();
    const auto bearer = std::ranges::find_if(world.creatures(), bears);
    REQUIRE(bearer != world.creatures().end());
    const auto id = bearer->id;
    const auto trips = world.trips().size();
    const auto camp = std::ranges::find(world.camps(), bearer->tribe, &evo::Camp::tribe);
    REQUIRE(camp != world.camps().end());
    const auto place = free_place(world, *bearer, camp->center, 3);
    REQUIRE(place);
    REQUIRE(world.move_creature(id, *place));
    const auto &way = with_id(world, id).wayfare;
    CHECK(way.started);
    CHECK_FALSE(way.stone_across);
    CHECK(way.from == *place);
    CHECK(way.last == *place);
    CHECK(way.walked == 0);
    CHECK(world.trips().size() == trips);
    auto crossings = world.tally().crossings;
    for (int tick = 0; tick < 60 * 60 && with_id(world, id).carried[stone] > 0; ++tick) {
        crossings = world.tally().crossings;
        world.tick();
    }
    CHECK(with_id(world, id).carried[stone] == 0);
    CHECK(world.tally().crossings == crossings);
}

TEST_CASE("a grazer with stone that is moved along the far bank still knows its ford, and carries the stone "
          "home over it, stored on the way too (#694)") {
    const auto stone = static_cast<std::size_t>(evo::Material::stone);
    evo::World world(evo::river_settings(), 1, evo::graduate_founders(evo::stored_schools()));
    const auto bears = [&](const evo::Creature &creature) {
        return creature.wayfare.stone_across && creature.carried[stone] > 0 &&
               world.river()->across(creature.position);
    };
    while (world.seconds() < 600 && std::ranges::none_of(world.creatures(), bears))
        world.tick();
    const auto bearer = std::ranges::find_if(world.creatures(), bears);
    REQUIRE(bearer != world.creatures().end());
    const auto id = bearer->id;
    const auto ford = bearer->wayfare.ford;
    REQUIRE(ford);
    const auto place = free_place(world, *bearer, bearer->position + Vec2{4, 0}, 3);
    REQUIRE(place);
    REQUIRE(world.river()->across(*place));
    REQUIRE(world.move_creature(id, *place));
    CHECK(with_id(world, id).wayfare.ford == ford);
    world.tick();
    CHECK(with_id(world, id).wayfare.ford == ford);
    CHECK_FALSE(with_id(world, id).wayfare.started);
    world = again(world);
    CHECK(with_id(world, id).wayfare.ford == ford);
    const auto goal = world.goal_of(with_id(world, id));
    REQUIRE(goal);
    const auto to_ford = world.river()->ford_center(*ford);
    CHECK(std::abs(goal->y - to_ford.y) < 3);
    for (int tick = 0; tick < 60 * 120 && world.river()->across(with_id(world, id).position); ++tick)
        world.tick();
    CHECK_FALSE(world.river()->across(with_id(world, id).position));
}

namespace {
struct Meadow {
    evo::Application application{1, {{steady(1, 0), 0}}, tireless(2)};
    kinetra::Camera2D camera;

    Meadow() {
        camera.viewport = {800, 600};
        application.set_view(evo::View::lab);
        application.advance(0.5, {}, camera);
        application.time().set_paused(true);
        application.advance(0, {}, camera);
    }
    std::uint32_t mover() const { return application.world().creatures()[0].id; }
    void move(std::uint32_t id, Vec2 place) {
        evo::Commands commands;
        commands.hand = evo::HandUse{HandTool::move, place, id};
        application.advance(0, commands, camera);
    }
};
}

TEST_CASE(
    "MOVE says before the click whether the creature can stand there, and why not, and it is a tool of LAB "
    "(#694)") {
    Meadow meadow;
    auto &application = meadow.application;
    const auto id = meadow.mover();
    const auto other = application.world().creatures()[1].position;
    const auto says = [&](Vec2 place, std::optional<std::uint32_t> creature) {
        return application.touch_refusal(HandTool::move, place, creature);
    };
    CHECK(says({0, 0}, std::nullopt) == "MOVE needs a creature.");
    CHECK(says({0, 0}, 999) == "This creature is gone.");
    CHECK(says({400, 0}, id) == "This lies outside the world.");
    CHECK(says(other, id) == "Another creature stands here.");
    const auto free = free_place(application.world(), application.world().creatures()[0], {-30, -30}, 6);
    REQUIRE(free);
    CHECK(says(*free, id).empty());
    const auto preview = application.hand_preview(HandTool::move, *free, id);
    CHECK(preview.ready);
    CHECK(preview.center == *free);
    CHECK(preview.radius == doctest::Approx(body));
    application.touch(HandTool::flood, *free);
    CHECK(says(*free, id) == "This lies under water.");
    application.set_view(evo::View::play);
    CHECK(says({20, 20}, id) == "MOVE is a tool of LAB");
    const auto before = application.world().fingerprint();
    meadow.move(id, {20, 20});
    CHECK(application.world().fingerprint() == before);
}

TEST_CASE("a moved creature is drawn at its new place at once, also while the world stands still, with no "
          "trail across the land (#694)") {
    Meadow meadow;
    auto &application = meadow.application;
    const auto id = meadow.mover();
    const auto free = free_place(application.world(), application.world().creatures()[0], {-30, -30}, 6);
    REQUIRE(free);
    std::vector<std::string> told;
    application.executed = [&](std::string_view line) { told.emplace_back(line); };
    meadow.move(id, *free);
    CHECK(application.drawn(application.world().creatures()[0]).position == *free);
    CHECK_FALSE(application.trail_start(id));
    CHECK(told == std::vector{evo::hand_command(HandTool::move, *free, id)});
    CHECK(told.front().starts_with("hand move " + std::to_string(id) + ' '));
    CHECK(application.touched() ==
          std::vector<std::pair<HandTool, std::uint64_t>>{{HandTool::move, std::uint64_t{1}}});
    CHECK(application.status().find(" moved by hand 1") != std::string::npos);
    application.time().set_paused(false);
    for (int frame = 0; frame < 5; ++frame) {
        application.advance(1.0 / 100, {}, meadow.camera);
        CHECK(kinetra::distance(application.drawn(application.world().creatures()[0]).position, *free) < 1);
    }
}

TEST_CASE("walks forget the way of one creature and keep the others' (#694)") {
    auto world = standing(tireless(2), {{0, 0}, {10, 0}}, steady(1, 0));
    evo::Walks walks;
    for (int tick = 0; tick < 120; ++tick) {
        world.tick();
        walks.observe(world);
    }
    const auto one = world.creatures()[0].id, other = world.creatures()[1].id;
    REQUIRE(walks.of(one).size() > 1);
    const auto kept = walks.of(other);
    walks.forget(one);
    CHECK(walks.of(one).empty());
    CHECK(walks.of(other) == kept);
}

TEST_CASE("the menu of a creature takes it up and lets it go, and its sentence follows the place aimed at "
          "(#694)") {
    Meadow meadow;
    auto &application = meadow.application;
    const auto id = meadow.mover();
    evo::HandMenu menu(application, {evo::HandTarget::creature, {}, id, application.worlds_begun()});
    const auto says = [&] { return evo::hand_sentence(application, menu, HandTool::move); };
    menu.light(HandTool::move);
    CHECK_FALSE(menu.lifted());
    CHECK(says().ready);
    const auto offered = says().text;
    menu.lift(true);
    CHECK(says().text != offered);
    menu.aim(Vec2{400, 0});
    CHECK_FALSE(says().ready);
    CHECK(says().text == "This lies outside the world.");
    menu.aim(Vec2{std::numeric_limits<float>::infinity(), 0});
    CHECK_FALSE(menu.aim());
    menu.aim(Vec2{20, 20});
    REQUIRE(menu.aim());
    menu.offer(true);
    CHECK(menu.lifted());
    menu.offer(false);
    CHECK_MESSAGE(!menu.lifted(), "PLAY has no MOVE");
    CHECK_FALSE(menu.aim());
}

TEST_CASE("a creature needs the room of its own body where it is put, so a big one is refused where a small "
          "one stands (#694)") {
    auto settings = tireless(3);
    evo::Body big;
    big.size = 1.5f;
    evo::World world(
        settings, 3,
        std::vector<evo::Founder>{{.brain = steady(0, 0)}, {.brain = steady(0, 0), .tribe = 1, .body = big}});
    const std::array<Vec2, 3> places{Vec2{0, 0}, Vec2{10, 0}, Vec2{20, 0}};
    for (std::size_t creature = 0; creature < places.size(); ++creature)
        world = evo::testing::with_creature_at(world, creature, places[creature]);
    const auto small = world.creatures()[0], large = world.creatures()[1], other = world.creatures()[2];
    const float little = 0.5f, much = 0.75f;
    REQUIRE(evo::body_radius(small, settings) == doctest::Approx(little));
    REQUIRE(evo::body_radius(large, settings) == doctest::Approx(much));
    REQUIRE(evo::body_radius(other, settings) == doctest::Approx(little));
    const Vec2 by_edge{40 - little - slack, 10};
    CHECK(world.standing_for(small, by_edge) == Standing::free);
    check_stays(world, large.id, by_edge, Standing::outside);
    const Vec2 by_other = other.position + Vec2{2 * little + slack, 0};
    CHECK(world.standing_for(small, by_other) == Standing::free);
    check_stays(world, large.id, by_other, Standing::taken);
    CHECK(world.move_creature(large.id, other.position + Vec2{little + much + slack, 0}));
    CHECK(world.move_creature(small.id, by_edge));
}

TEST_CASE("each move counts, the place a creature leaves is free for the next, and nobody else changes "
          "(#694)") {
    auto world = standing(tireless(3), {{0, 0}, {10, 0}, {20, 0}}, steady(1, 0));
    evo::testing::run(world, 30);
    const auto one = world.creatures()[0], next = world.creatures()[1], bystander = world.creatures()[2];
    check_stays(world, next.id, one.position, Standing::taken);
    REQUIRE(world.move_creature(one.id, {-20, 20}));
    CHECK(with_id(world, next.id).position == next.position);
    CHECK(with_id(world, next.id).velocity == next.velocity);
    REQUIRE(world.move_creature(next.id, one.position));
    CHECK(world.tally().moved == 2);
    REQUIRE(world.move_creature(next.id, next.position));
    CHECK(world.tally().moved == 3);
    CHECK(with_id(world, bystander.id).position == bystander.position);
    CHECK(with_id(world, bystander.id).velocity == bystander.velocity);
    CHECK(with_id(world, bystander.id).energy == bystander.energy);
    CHECK(world.creatures().size() == 3);
}

TEST_CASE("the hand moves a hunter too, and it catches the grazer it is put beside, which it could not "
          "reach before (#694)") {
    auto settings = bare(1, 1);
    settings.half_extents = {40, 40};
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e5f;
    evo::World world(settings, 3,
                     std::vector<evo::Founder>{{steady(0, 0), 0}, {steady(1, 0), 1, evo::Role::hunter}});
    const auto hunter = std::ranges::find(world.creatures(), evo::Role::hunter, &evo::Creature::role)->id;
    const auto grazer = std::ranges::find(world.creatures(), evo::Role::grazer, &evo::Creature::role)->id;
    REQUIRE(world.move_creature(grazer, {30, 30}));
    REQUIRE(world.move_creature(hunter, {-30, -30}));
    evo::testing::run(world, 10);
    REQUIRE(world.tally().caught == 0);
    const auto from = with_id(world, hunter);
    REQUIRE(world.move_creature(hunter, with_id(world, grazer).position - from.facing * (2 * body + slack)));
    CHECK(with_id(world, hunter).role == evo::Role::hunter);
    evo::testing::run(world, 60);
    CHECK(world.tally().caught == 1);
}

TEST_CASE("a region that a grazer is put in counts as reached, once, and one that a hunter is put in does "
          "not (#694)") {
    auto settings = evo::regions_settings(evo::Region::meadow);
    settings.founders = settings.hunters = 1;
    settings.night.on = false;
    const evo::World start(
        settings, 3, std::vector<evo::Founder>{{steady(0, 0), 0}, {steady(0, 0), 1, evo::Role::hunter}});
    REQUIRE_FALSE(start.reached(evo::Region::maze));
    const auto told = [](const evo::World &world) {
        return std::ranges::count_if(world.chronicle(), [](const evo::Event &event) {
            return event.kind == evo::EventKind::reached && event.region == evo::Region::maze;
        });
    };
    for (const auto role : {evo::Role::hunter, evo::Role::grazer}) {
        CAPTURE(static_cast<int>(role));
        auto world = start;
        const auto mover = std::ranges::find(world.creatures(), role, &evo::Creature::role);
        REQUIRE(mover != world.creatures().end());
        const auto place = free_place(world, *mover, evo::region_place(evo::Region::maze).area.center(), 8);
        REQUIRE(place);
        REQUIRE(world.move_creature(mover->id, *place));
        evo::testing::run(world, 5);
        CHECK(world.reached(evo::Region::maze) == (role == evo::Role::grazer));
        CHECK(told(world) == (role == evo::Role::grazer ? 1 : 0));
    }
}

TEST_CASE("the lands of the tribes are drawn over the whole open world, also with grazers put at its far "
          "corners (#694)") {
    auto world = evo::stored_open_world();
    const float edge = evo::OpenTerrain::coordinate_limit - 2 * evo::OpenTerrain::tile_size;
    const auto &creatures = world.creatures();
    std::vector<std::uint32_t> grazers;
    for (const auto &creature : creatures)
        if (creature.role == evo::Role::grazer)
            grazers.push_back(creature.id);
    REQUIRE(grazers.size() > 2);
    for (const float side : {1.f, -1.f}) {
        const auto id = grazers[side > 0 ? 0 : 1];
        const auto place = free_place(world, with_id(world, id), {side * edge, side * edge}, 8);
        REQUIRE(place);
        REQUIRE(world.move_creature(id, *place));
        const auto lands = evo::territories(world);
        REQUIRE_FALSE(lands.influence.empty());
        const auto &grid = lands.influence.front().strength;
        CHECK(grid.cell_of(*place).has_value());
        CHECK(grid.size() <= 2 * evo::overlay_cell_limit);
    }
}

TEST_CASE("a creature put at the far edge of the open world is stored, read back and goes on the same "
          "(#694)") {
    auto settings = tireless(1);
    settings.habitat = evo::Habitat::open;
    settings.rocks = 3;
    auto world = standing(settings, {{0, 0}}, steady(1, 0));
    const auto id = world.creatures()[0].id;
    const float edge = evo::OpenTerrain::coordinate_limit - evo::OpenTerrain::tile_size;
    check_stays(world, id, {edge, 0}, Standing::outside);
    const auto place = free_place(world, world.creatures()[0], {edge - 10, 10 - edge}, 8);
    REQUIRE(place);
    REQUIRE(world.move_creature(id, *place));
    auto twin = again(world);
    CHECK(twin.creatures()[0].position == *place);
    evo::testing::run(world, 30);
    evo::testing::run(twin, 30);
    CHECK(twin.fingerprint() == world.fingerprint());
}
