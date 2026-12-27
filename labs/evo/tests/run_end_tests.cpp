#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/run_end.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <sstream>
#include <vector>

namespace {

using evo::Ending;
using evo::Region;
using evo::Rung;

constexpr std::uint32_t field_seed = 1;

std::vector<evo::Founder> line_founders() {
    return evo::graduate_founders(evo::stored_schools());
}

evo::WorldSettings starving_line() {
    auto settings = evo::one_line_settings();
    settings.food_per_second = 0;
    settings.food_at_start = 0;
    return settings;
}

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}

std::size_t grazers(const evo::World &world) {
    return static_cast<std::size_t>(
        std::ranges::count(world.creatures(), evo::Role::grazer, &evo::Creature::role));
}

template <typename Done>
void run_until(evo::Application &application, kinetra::Camera2D &camera, double frame, double seconds,
               Done done) {
    while (!done() && application.world().seconds() < seconds)
        application.advance(frame, {}, camera);
}

void run_to_end(evo::Application &application, kinetra::Camera2D &camera, double frame = 1) {
    run_until(application, camera, frame, 600, [&] { return application.run_end().has_value(); });
    REQUIRE(application.run_end());
}

evo::WorldSettings villagers() {
    auto settings = evo::testing::bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.crafts = 4;
    settings.fire_wood_seconds = 1e6f;
    settings.craft_chance = 1;
    settings.population_limit = 3;
    return settings;
}

evo::World world_with_field() {
    evo::World world(evo::one_line_settings(), field_seed, line_founders());
    while (world.tally().fields == 0 && world.seconds() < 600)
        world.tick();
    REQUIRE(world.tally().fields == 1);
    return world;
}

evo::Lineage dead_line() {
    evo::World world(starving_line(), 7, line_founders());
    evo::Lineage lineage;
    lineage.observe(world);
    while (lineage.living() > 0 && world.seconds() < 600) {
        world.tick();
        lineage.observe(world);
    }
    REQUIRE(lineage.living() == 0);
    return lineage;
}

std::uint64_t in_view(const evo::Application &application, kinetra::Vec2 point) {
    return static_cast<std::uint64_t>(std::ranges::count_if(
        application.world().creatures(), [&](const auto &creature) { return creature.position == point; }));
}

}

TEST_CASE("a line wins with its first field, and from the maze and the rift by reaching the river (#1206)") {
    CHECK(evo::goal_of(evo::one_line_settings()) == evo::Goal::field);
    CHECK(evo::goal_of(evo::river_settings()) == evo::Goal::field);
    CHECK(evo::goal_of(evo::regions_settings(Region::meadow)) == evo::Goal::field);
    CHECK(evo::goal_of(evo::regions_settings(Region::river)) == evo::Goal::field);
    CHECK(evo::goal_of(evo::regions_settings(Region::maze)) == evo::Goal::river);
    CHECK(evo::goal_of(evo::regions_settings(Region::rift)) == evo::Goal::river);
}

TEST_CASE(
    "a run is won in the tick of its first field, the same at one tick and at a hundred a frame (#1206)") {
    evo::Application slow(field_seed, line_founders(), evo::one_line_settings());
    evo::Application fast(field_seed, line_founders(), evo::one_line_settings());
    slow.stop_at_end = fast.stop_at_end = true;
    fast.ups = 6000;
    auto slow_camera = window(), fast_camera = window();
    run_to_end(slow, slow_camera, 1.0 / 60);
    run_to_end(fast, fast_camera, 1.0 / 60);
    const auto &end = *slow.run_end();
    CHECK(end.ending == Ending::field);
    CHECK(end.won());
    REQUIRE(slow.ladder().reached(Rung::field));
    CHECK(end.tick == slow.ladder().reached(Rung::field)->tick);
    CHECK(end.generation == slow.ladder().reached(Rung::field)->generation);
    CHECK(slow.world().ticks() == end.tick + 1);
    CHECK(fast.run_end()->tick == end.tick);
    CHECK(fast.run_end()->most_alive == end.most_alive);
    CHECK(fast.run_end()->family == end.family);
    CHECK(fast.world().ticks() == slow.world().ticks());
    CHECK(fast.world().fingerprint() == slow.world().fingerprint());
    for (const auto &creature : fast.world().creatures())
        CHECK_MESSAGE(in_view(fast, fast.drawn(creature).position) == 1, "the last tick is drawn");
}

TEST_CASE("a run that ended stands still in PLAY, goes on in LAB, and keeps its first ending (#1206)") {
    evo::Application application(field_seed, line_founders(), evo::one_line_settings());
    application.stop_at_end = true;
    auto camera = window();
    run_to_end(application, camera);
    CHECK(application.ended());
    const auto ticks = application.world().ticks();
    const auto family = application.run_end()->family.size();
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == ticks);
    application.set_view(evo::View::lab);
    CHECK_FALSE(application.ended());
    for (int second = 0; second < 30; ++second)
        application.advance(1, {}, camera);
    CHECK(application.world().ticks() >= ticks + 1799);
    CHECK(application.world().tally().births + 1 > family);
    application.set_view(evo::View::play);
    CHECK(application.ended());
    CHECK(application.run_end()->family.size() == family);
    CHECK(application.run_end()->ending == Ending::field);
}

TEST_CASE("an application that is not asked to stop runs past an ending as a world alone does (#1206)") {
    evo::Application application(3, line_founders(), starving_line());
    evo::World world(starving_line(), 3, line_founders());
    auto camera = window();
    for (int second = 0; second < 120; ++second)
        application.advance(1, {}, camera);
    REQUIRE(application.run_end());
    CHECK(application.run_end()->ending == Ending::died_out);
    CHECK_FALSE(application.ended());
    REQUIRE(application.world().ticks() > application.run_end()->tick + 600);
    while (world.ticks() < application.world().ticks())
        world.tick();
    CHECK(world.fingerprint() == application.world().fingerprint());
}

TEST_CASE("a run is lost in the tick its last grazer dies, while hunters still live (#1206)") {
    evo::Application application(3, line_founders(), starving_line());
    application.stop_at_end = true;
    application.give_hunter_founder(
        {.brain = evo::testing::steady(0, 0), .tribe = 0, .role = evo::Role::hunter});
    auto camera = window();
    application.advance(0, {}, camera);
    run_until(application, camera, 1.0 / 60, 600, [&] {
        const auto creatures = application.world().creatures();
        return creatures.front().energy < 0.5f;
    });
    REQUIRE_FALSE(application.run_end());
    application.set_view(evo::View::lab);
    const auto founder = application.world().creatures().front().position;
    const auto center = application.world().bounds().center();
    application.touch(evo::HandTool::hunters, center + (center - founder));
    application.set_view(evo::View::play);
    REQUIRE(application.world().creatures().size() > 1);
    run_to_end(application, camera);
    CHECK(application.run_end()->ending == Ending::died_out);
    CHECK_FALSE(application.run_end()->won());
    CHECK(application.run_end()->tick == application.world().ticks());
    CHECK(grazers(application.world()) == 0);
    CHECK_FALSE(application.world().creatures().empty());
}

TEST_CASE("the lineage holds every birth and death of the line, each after its parent (#1206)") {
    evo::World world(evo::one_line_settings(), 2, line_founders());
    evo::Lineage lineage;
    lineage.observe(world);
    std::set<std::uint32_t> seen;
    std::size_t most = 0;
    std::uint32_t newest = 0;
    const auto count = [&] {
        std::size_t alive = 0;
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::grazer) {
                seen.insert(creature.id);
                newest = std::max(newest, creature.generation);
                ++alive;
            }
        most = std::max(most, alive);
    };
    count();
    while (world.seconds() < 400) {
        world.tick();
        lineage.observe(world);
        count();
    }
    CHECK_MESSAGE(world.tally().night_hunters > 0, "the night's hunters are no part of the family");
    REQUIRE(lineage.kin().size() == seen.size());
    CHECK(lineage.kin().size() == world.tally().births + 1);
    CHECK(lineage.living() == grazers(world));
    CHECK(lineage.most_alive() == most);
    CHECK(lineage.generation() == newest);
    std::set<std::uint32_t> living;
    for (const auto &creature : world.creatures())
        living.insert(creature.id);
    for (std::size_t index = 0; index < lineage.kin().size(); ++index) {
        const auto &kin = lineage.kin()[index];
        CHECK(seen.contains(kin.id));
        CHECK(kin.died.has_value() == !living.contains(kin.id));
        CHECK(kin.parent.has_value() == (index > 0));
        if (!kin.parent)
            continue;
        REQUIRE(*kin.parent < index);
        CHECK(kin.generation == lineage.kin()[*kin.parent].generation + 1);
    }
}

TEST_CASE("AGAIN after a win takes the next seed, with an empty ladder and family (#1206)") {
    evo::Application application(field_seed, line_founders(), evo::one_line_settings());
    application.stop_at_end = true;
    auto camera = window();
    run_to_end(application, camera);
    application.play_again();
    CHECK(application.seed() == field_seed + 1);
    CHECK(application.world().seed() == field_seed + 1);
    CHECK(application.world().ticks() == 0);
    CHECK_FALSE(application.run_end());
    CHECK_FALSE(application.ladder().reached(Rung::child));
    application.advance(1, {}, camera);
    CHECK_FALSE(application.ended());
    CHECK(application.world().ticks() == 60);
    CHECK(application.line_name() == evo::line_name(field_seed + 1));
}

TEST_CASE("TRY AGAIN after a loss keeps the seed, and untouched it ends the same way (#1206)") {
    evo::Application application(7, line_founders(), starving_line());
    application.stop_at_end = true;
    auto camera = window();
    run_to_end(application, camera);
    const auto first = *application.run_end();
    REQUIRE_FALSE(first.won());
    application.play_again();
    CHECK(application.seed() == 7);
    CHECK(application.world().ticks() == 0);
    CHECK_FALSE(application.run_end());
    run_to_end(application, camera);
    CHECK(application.run_end()->tick == first.tick);
    CHECK(application.run_end()->family == first.family);
}

TEST_CASE("a loaded world takes the next seed after a win, and its own start again after a loss (#1206)") {
    auto camera = window();
    evo::World won(evo::one_line_settings(), field_seed, line_founders());
    evo::testing::run(won, 60 * 300);
    evo::Application winner(won);
    winner.stop_at_end = true;
    run_to_end(winner, camera);
    REQUIRE(winner.run_end()->won());
    CHECK_MESSAGE(winner.run_end()->family.size() < winner.world().tally().births,
                  "a loaded world knows only those alive when it was loaded");
    winner.play_again();
    CHECK(winner.seed() == field_seed + 1);
    CHECK(winner.world().ticks() == 0);
    winner.restart();
    CHECK(winner.seed() == field_seed + 2);

    evo::World lost(starving_line(), 7, line_founders());
    evo::testing::run(lost, 60);
    evo::Application loser(lost);
    loser.stop_at_end = true;
    run_to_end(loser, camera);
    REQUIRE_FALSE(loser.run_end()->won());
    loser.play_again();
    CHECK(loser.seed() == 7);
    CHECK(loser.world().ticks() == 60);
    CHECK(loser.world().fingerprint() == lost.fingerprint());
}

TEST_CASE("a loaded world's ladder says of an earlier step only what the world still tells (#1206)") {
    constexpr std::uint32_t loaded_seed = 2;
    for (const auto &[carcasses, loaded_at] : {std::pair{false, 240}, std::pair{true, 350}}) {
        CAPTURE(carcasses);
        auto settings = evo::regions_settings(Region::meadow);
        settings.carcasses.on = carcasses;
        auto camera = window();
        evo::Application played(loaded_seed, line_founders(), settings);
        played.stop_at_end = true;
        run_to_end(played, camera);

        evo::World world(settings, loaded_seed, line_founders());
        evo::testing::run(world, 60 * loaded_at);
        evo::Application loaded(world);
        loaded.stop_at_end = true;
        run_to_end(loaded, camera);
        REQUIRE(loaded.run_end()->tick == played.run_end()->tick);

        const auto &whole = played.run_end()->ladder, &part = loaded.run_end()->ladder;
        REQUIRE(part.reached(Rung::child));
        CHECK_FALSE(part.reached(Rung::child)->tick);
        CHECK_FALSE(part.reached(Rung::child)->generation);
        for (const auto rung : {Rung::camp, Rung::fire, Rung::hut}) {
            CAPTURE(evo::rung_name(rung));
            REQUIRE(whole.reached(rung));
            REQUIRE(part.reached(rung));
            CHECK(whole.reached(rung)->generation);
            CHECK(part.reached(rung)->tick == whole.reached(rung)->tick);
            CHECK_FALSE(part.reached(rung)->generation);
        }
        REQUIRE(whole.reached(Rung::field)->tick.value() > world.ticks());
        CHECK(part.reached(Rung::field) == whole.reached(Rung::field));
    }
}

TEST_CASE("a cart from before the first look at a world is told as earlier (#1206)") {
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0, evo::Role::grazer,
                                              evo::Handicap::none,
                                              static_cast<std::uint8_t>(evo::Craft::fire)}};
    evo::World world(villagers(), 5, founders);
    while (world.tally().carts == 0 && world.seconds() < 240)
        world.tick();
    REQUIRE(world.tally().carts == 1);
    evo::Ladder ladder;
    ladder.observe(world);
    REQUIRE(ladder.reached(Rung::cart));
    CHECK_FALSE(ladder.reached(Rung::cart)->tick);
    CHECK_FALSE(ladder.reached(Rung::cart)->generation);
    REQUIRE(ladder.reached(Rung::field));
    CHECK(ladder.reached(Rung::field)->tick);
}

TEST_CASE("a new run keeps the rules changed in LAB, after a loss and after a win (#1206)") {
    using evo::LiveRule;
    auto camera = window();
    for (const bool wins : {true, false}) {
        CAPTURE(wins);
        evo::Application application(wins ? field_seed : 7, line_founders(),
                                     wins ? evo::one_line_settings() : starving_line());
        application.stop_at_end = true;
        const auto own = application.world().rules();
        run_to_end(application, camera);
        REQUIRE(application.run_end()->won() == wins);
        application.set_view(evo::View::lab);
        application.change_rule(LiveRule::food, 0.5f);
        application.change_rule(LiveRule::mutation, 0.2f);
        application.set_view(evo::View::play);
        const auto changed = application.world().rules();
        REQUIRE_FALSE(changed == own);
        application.play_again();
        CHECK(application.world().ticks() == 0);
        CHECK(application.world().rules() == changed);
        application.restart();
        CHECK_MESSAGE(application.world().rules() == changed, "as RESTART does");
        application.reset_rules();
        CHECK(application.world().rules() == own);
    }
}

TEST_CASE("a world loaded past its first field is not won by the field it already has (#1206)") {
    evo::World world(evo::one_line_settings(), field_seed, line_founders());
    evo::testing::run(world, 60 * 320);
    REQUIRE(world.tally().fields > 0);
    evo::Application application(world);
    application.stop_at_end = true;
    auto camera = window();
    for (int second = 0; second < 5; ++second)
        application.advance(1, {}, camera);
    CHECK(application.ladder().reached(Rung::field));
    CHECK_FALSE(application.run_end());
}

TEST_CASE("from the rift the family wins when it reaches the river, whatever it built before (#1206)") {
    evo::Application application(2, line_founders(), evo::regions_settings(Region::rift));
    application.stop_at_end = true;
    application.ups = 600;
    auto camera = window();
    run_until(application, camera, 1.0 / 60, 1500, [&] { return application.run_end().has_value(); });
    REQUIRE(application.run_end());
    CHECK(application.run_end()->ending == Ending::river);
    CHECK(application.world().reached(Region::river));
    CHECK(application.world().ticks() == application.run_end()->tick + 1);

    evo::Ladder climbed;
    climbed.observe(world_with_field());
    REQUIRE(climbed.reached(Rung::field));
    const evo::World begun(evo::regions_settings(Region::rift), 2, line_founders());
    evo::Lineage family;
    family.observe(begun);
    CHECK_MESSAGE(!evo::run_end(begun, climbed, family, 0), "a field alone wins nothing from the rift");
}

TEST_CASE("a world of the river or of places ends only with one founder and no rescue (#1206)") {
    std::vector<evo::WorldSettings> worlds{evo::river_settings()};
    for (const auto start : evo::all_regions)
        worlds.push_back(evo::regions_settings(start));
    const auto starved = [](evo::WorldSettings settings) {
        settings.food_per_second = 0;
        settings.food_at_start = 0;
        evo::Application application(1, line_founders(), settings);
        application.stop_at_end = true;
        application.ups = 600;
        auto camera = window();
        for (int frame = 0; frame < 600 && !application.run_end(); ++frame)
            application.advance(0.1, {}, camera);
        CHECK(application.one_line());
        CHECK(application.ended() == application.run_end().has_value());
        CHECK(grazers(application.world()) == 0);
        return application.run_end().has_value();
    };
    for (const auto &line : worlds) {
        CAPTURE(evo::world_card(line));
        CHECK(evo::has_ending(line));
        CHECK(starved(line));
        auto families = line;
        families.founders = 2;
        CHECK_FALSE(evo::has_ending(families));
        CHECK_FALSE(starved(families));
        auto rescued = line;
        rescued.rescue_below = 6;
        CHECK_FALSE(evo::has_ending(rescued));
    }
}

TEST_CASE("a world of many families has no ending (#1206)") {
    auto settings = starving_line();
    settings.founders = 2;
    evo::Application application(1, line_founders(), settings);
    application.stop_at_end = true;
    auto camera = window();
    for (int second = 0; second < 120; ++second)
        application.advance(1, {}, camera);
    CHECK(application.world().creatures().empty());
    CHECK_FALSE(application.run_end());
}

TEST_CASE("a time of the ladder is told in minutes and seconds") {
    CHECK(evo::run_time(0, 1.f / 60) == "0:00");
    CHECK(evo::run_time(300, 1.f / 60) == "0:05");
    CHECK(evo::run_time(34200, 1.f / 60) == "9:30");
    CHECK(evo::run_time(219660, 1.f / 60) == "61:01");
}

TEST_CASE("the ladder's CART is reached in the tick the first cart is built (#1206)") {
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0, evo::Role::grazer,
                                              evo::Handicap::none,
                                              static_cast<std::uint8_t>(evo::Craft::fire)}};
    evo::World world(villagers(), 5, founders);
    evo::Ladder ladder;
    ladder.observe(world);
    while (world.tally().carts == 0 && world.seconds() < 240) {
        CHECK_FALSE(ladder.reached(Rung::cart));
        world.tick();
        ladder.observe(world);
    }
    REQUIRE(world.tally().carts == 1);
    REQUIRE(ladder.reached(Rung::field));
    REQUIRE(ladder.reached(Rung::cart));
    CHECK(ladder.reached(Rung::cart)->tick.value() + 1 >= world.ticks());
    CHECK(ladder.reached(Rung::cart)->tick.value() <= world.ticks());
    CHECK(ladder.reached(Rung::cart)->generation == 0);
}

TEST_CASE("a field laid out in the tick the last grazer dies wins the run (#1206)") {
    const auto world = world_with_field();
    evo::Ladder ladder;
    ladder.observe(world);
    const auto end = evo::run_end(world, ladder, dead_line(), 0);
    REQUIRE(end);
    CHECK(end->ending == Ending::field);
    CHECK(end->tick + 1 == world.ticks());
}

TEST_CASE("a line that dies after a field from before it was loaded has lost (#1206)") {
    const auto world = world_with_field();
    evo::Ladder ladder;
    ladder.observe(world);
    const auto end = evo::run_end(world, ladder, dead_line(), world.ticks());
    REQUIRE(end);
    CHECK(end->ending == Ending::died_out);
    CHECK(end->tick == world.ticks());
}

TEST_CASE("neither a single step nor a run to a later moment moves a world that ended (#1206)") {
    evo::Application application(7, line_founders(), starving_line());
    application.stop_at_end = true;
    auto camera = window();
    run_to_end(application, camera);
    const auto ticks = application.world().ticks();
    application.time().set_paused(true);
    application.time().request_step();
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == ticks);
    application.time().set_paused(false);
    application.time().run_to(ticks, ticks + 600);
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == ticks);
}

TEST_CASE("a run that ends in LAB has the ending it has in PLAY (#1206)") {
    evo::Application play(7, line_founders(), starving_line());
    evo::Application lab(7, line_founders(), starving_line());
    play.stop_at_end = lab.stop_at_end = true;
    lab.set_view(evo::View::lab);
    auto play_camera = window(), lab_camera = window();
    run_to_end(play, play_camera);
    run_to_end(lab, lab_camera);
    CHECK_FALSE(lab.ended());
    CHECK(lab.run_end()->ending == play.run_end()->ending);
    CHECK(lab.run_end()->tick == play.run_end()->tick);
    CHECK(lab.run_end()->family == play.run_end()->family);
    CHECK(lab.run_end()->most_alive == play.run_end()->most_alive);
    lab.set_view(evo::View::play);
    CHECK(lab.ended());
}
