#include "evo/open_world.h"
#include "evo/snapshot.h"
#include "evo/tick_systems.h"
#include "evo/world.h"
#include "test_worlds.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/snapshot.h>

#include <algorithm>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string stored(const evo::World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

std::vector<evo::Founder> founders(std::uint32_t seed) {
    std::mt19937 random(seed);
    return {{evo::Brain::random(random, 0.6f), 0},
            {evo::Brain::random(random, 0.6f), 1},
            {evo::Brain::random(random, 0.6f), 2, evo::Role::hunter}};
}

void check_goes_on(const evo::WorldSettings &settings, std::uint32_t seed, int before, int after) {
    evo::World world(settings, seed, founders(seed));
    evo::testing::run(world, before);
    const auto text = stored(world);
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    CHECK(again.seed() == seed);
    CHECK(again.ticks() == world.ticks());
    CHECK(again.creatures().size() == world.creatures().size());
    evo::testing::run(world, after);
    evo::testing::run(again, after);
    CHECK_MESSAGE(stored(again) == stored(world), "the restored world parted from the one that ran on");
    CHECK(again.tally().births == world.tally().births);
}

std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

void check_refused(const std::string &text, const std::string &reason) {
    CHECK_THROWS_WITH_AS(restored(text, {}), doctest::Contains(reason.c_str()), std::runtime_error);
}
}

TEST_CASE("a stored meadow with hunters goes on as the meadow that ran on") {
    evo::WorldSettings settings;
    settings.hunters = 6;
    check_goes_on(settings, 3, 900, 600);
}

TEST_CASE("a stored maze, with imitation and experience, goes on as the maze that ran on") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    settings.imitation_rate = 0.05f;
    settings.experience_rate = evo::experience_learning_rate;
    check_goes_on(settings, 4, 900, 600);
}

TEST_CASE("a stored meadow of patches, with a deaf line, goes on as the one that ran on") {
    auto settings = evo::with_patches({});
    auto lines = founders(5);
    lines[1].handicap = evo::Handicap::deaf;
    evo::World world(settings, 5, lines);
    evo::testing::run(world, 900);
    auto again = restored(stored(world), settings);
    REQUIRE(again.patches().size() == world.patches().size());
    evo::testing::run(world, 600);
    evo::testing::run(again, 600);
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a stored settling world keeps its camps, its know-how and its chronicle, and goes on") {
    evo::WorldSettings settings;
    settings.settling = true;
    settings.hunters = 4;
    auto lines = founders(6);
    for (auto &line : lines)
        line.know_how = 127;
    evo::World world(settings, 6, lines);
    evo::testing::run(world, 60 * 60);
    REQUIRE_FALSE(world.camps().empty());
    REQUIRE_FALSE(world.chronicle().empty());
    REQUIRE_FALSE(world.materials().empty());
    const auto text = stored(world);
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    REQUIRE(again.camps().size() == world.camps().size());
    CHECK(again.camps().front().center == world.camps().front().center);
    CHECK(again.camps().front().fire == world.camps().front().fire);
    CHECK(again.chronicle().size() == world.chronicle().size());
    CHECK(again.creatures().front().know_how == world.creatures().front().know_how);
    CHECK(again.creatures().front().temperament.diligence == world.creatures().front().temperament.diligence);
    evo::testing::run(world, 20 * 60);
    evo::testing::run(again, 20 * 60);
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a stored rift goes on as the rift that ran on, closed and open, with tools") {
    evo::Genome ahead{};
    ahead[(evo::senses::count + 1) * evo::hidden_count + evo::hidden_count] = 4;
    auto settings = evo::testing::bare(96, 0);
    settings.habitat = evo::Habitat::rift;
    settings.tools = true;
    settings.experience_rate = evo::experience_learning_rate;
    settings.food_at_start = settings.food_limit = 16;
    settings.population_limit = settings.founders;
    settings.rest_cost = settings.speed_cost = 0;
    const std::vector<evo::Founder> lines{{evo::Brain(ahead), 0}};
    evo::World world(settings, 7, lines);
    evo::testing::run(world, 120);
    REQUIRE(world.rift_gate());
    REQUIRE(world.work_sites());
    auto closed = restored(stored(world), settings);
    CHECK(closed.rift_gate().has_value());
    CHECK(closed.rift_hits() == world.rift_hits());
    CHECK(closed.stones().size() == world.stones().size());
    for (int tick = 0; tick < 1800 && world.rift_gate(); ++tick) {
        world.tick();
        closed.tick();
    }
    REQUIRE(world.beyond_rift());
    CHECK(stored(closed) == stored(world));
    auto open = restored(stored(world), settings);
    CHECK_FALSE(open.rift_gate());
    CHECK(open.bounds().max.x == world.bounds().max.x);
    CHECK(open.walls().size() == 2);
    evo::testing::run(world, 480);
    evo::testing::run(open, 480);
    CHECK(stored(open) == stored(world));
}

TEST_CASE("a stored open world keeps the terrain it revealed, and goes on, settling") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    settings.settling = true;
    evo::World world(settings, 8, founders(8));
    world.explore({{300, 300}, {340, 340}});
    evo::testing::run(world, 900);
    REQUIRE(world.open_terrain());
    const auto squares = world.open_terrain()->size();
    auto again = restored(stored(world), settings);
    REQUIRE(again.open_terrain());
    CHECK(again.open_terrain()->size() == squares);
    const auto *far = again.open_terrain()->at({320, 320});
    REQUIRE(far);
    CHECK(far->rock.position == world.open_terrain()->at({320, 320})->rock.position);
    CHECK_FALSE(world.open_terrain()->at({320, 320})->explored);
    CHECK(far->explored);
    evo::testing::run(world, 600);
    evo::testing::run(again, 600);
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a stored open world remembers the food of the hand, as version 4, and goes on") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    settings.settling = true;
    evo::World world(settings, 8, founders(8));
    evo::testing::run(world, 300);
    CHECK(stored(world).starts_with("evo-world 2\n"));
    int scattered = 0;
    for (int hand = 0; hand < 20; ++hand)
        scattered += world.scatter_food({300, 300});
    REQUIRE(scattered > 0);
    REQUIRE(world.food().size() > static_cast<std::size_t>(settings.food_limit));
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 4\n"));
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    evo::testing::run(world, 600);
    evo::testing::run(again, 600);
    CHECK(stored(again) == stored(world));
    const auto far = std::ranges::count_if(
        again.food(), [](kinetra::Vec2 piece) { return kinetra::distance(piece, {300, 300}) < 10; });
    CHECK(far == scattered);
}

TEST_CASE("a restored world lives on under the rules it is given, and keeps its own shape") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    settings.half_extents = {24, 16};
    settings.settling = true;
    evo::World world(settings, 9, founders(9));
    evo::testing::run(world, 300);
    evo::WorldSettings rules;
    rules.lifespan = 30;
    const auto again = restored(stored(world), rules);
    CHECK(again.settings().habitat == evo::Habitat::maze);
    CHECK(again.settings().half_extents == settings.half_extents);
    CHECK(again.settings().settling);
    CHECK_FALSE(again.settings().tools);
    CHECK(again.settings().lifespan == 30);
    CHECK(again.walls().size() == world.walls().size());
    CHECK(again.founders().size() == 3);
    rules.lifespan = -1;
    CHECK_THROWS_AS(restored(stored(world), rules), std::invalid_argument);
}

TEST_CASE("restored refuses what is no stored world, and says why") {
    evo::WorldSettings settings;
    settings.settling = true;
    evo::World world(settings, 2, founders(2));
    evo::testing::run(world, 120);
    const auto text = stored(world);
    check_refused("", "the line 'evo-world' is missing");
    check_refused(changed(text, "evo-world 2", "evo-snapshot 3"),
                  "expected 'evo-world' and found 'evo-snapshot'");
    check_refused(changed(text, "evo-world 2", "evo-world 1"), "this program reads versions 2 to 11");
    check_refused(changed(text, "senses 32 ", "senses 31 "), "its brains have another layout");
    check_refused(changed(text, "habitat meadow", "habitat desert"), "unknown habitat 'desert'");
    check_refused(changed(text, "\nticks ", "\ntocks "), "expected 'ticks' and found 'tocks'");
    check_refused(changed(text, "\nshape 1 0", "\nshape 2 0"),
                  "value 1 of a line 'shape' is missing or out of range");
    check_refused(changed(text, "\ncreatures ", "\ncreatures 9999999 "),
                  "value 1 of a line 'creatures' is missing or out of range");
    check_refused(changed(text, "\nextents 42000000", "\nextents 7f800000"),
                  "value 1 of a line 'extents' is not finite");
    check_refused(changed(text, "\nextents 42000000", "\nextents 4200000"),
                  "value 1 of a line 'extents' is not eight hexadecimal digits");
    check_refused(changed(text, "\nstream ", "\nstreams "), "a random stream is missing or malformed");
    check_refused(changed(text, "\nend\n", "\n"), "the line 'end' is missing");
    check_refused(text.substr(0, text.find("\nfood ")), "the line 'food' is missing");
    const auto creature = text.find("\nc ");
    REQUIRE(creature != std::string::npos);
    check_refused(text.substr(0, creature + 40) + "\n" + text.substr(text.find("\nfood ")),
                  "of a line 'c' is");
}

TEST_CASE("restored refuses a world of which any random stream is not exactly 624 numbers") {
    evo::World world({}, 2, founders(2));
    evo::testing::run(world, 120);
    const auto text = stored(world);
    const std::string reason = "a random stream is missing or malformed";
    int streams = 0;
    for (auto at = text.find("\nstream "); at != std::string::npos; at = text.find("\nstream ", at + 1)) {
        CAPTURE(streams);
        ++streams;
        const auto end = text.find('\n', at + 1);
        const auto last = text.rfind(' ', end);
        check_refused(text.substr(0, end) + " 624" + text.substr(end), reason);
        check_refused(text.substr(0, last) + text.substr(end), reason);
        check_refused(text.substr(0, last) + " 4294967296" + text.substr(end), reason);
        check_refused(text.substr(0, at) + text.substr(end), reason);
    }
    CHECK(streams == 6);
}

TEST_CASE("a world the hand gave stone is stored as version 9 with a keyed line 'hand' (#694)") {
    evo::World plain(evo::WorldSettings{}, 2, founders(2));
    CHECK_FALSE(plain.give_stone({0, 0}));
    CHECK(stored(plain).starts_with("evo-world 2\n"));
    const evo::WorldSettings settings;
    auto world = evo::stored_open_world(settings);
    REQUIRE_FALSE(world.camps().empty());
    REQUIRE(world.give_stone(world.camps().front().center));
    const auto text = stored(world);
    REQUIRE(text.starts_with("evo-world 9\n"));
    CHECK(text.find("\nbrain reflex ") != std::string::npos);
    CHECK(text.find("\nhand stones 4\n") != std::string::npos);
    CHECK(stored(restored(text, settings)) == text);
    evo::testing::restore_and_compare(world, settings, 30, [](bool same) { REQUIRE(same); });

    CHECK(restored(changed(text, "\nhand stones 4\n", "\nhand\n"), settings).tally().hand_stones == 0);
    check_refused(changed(text, "\nhand stones 4\n", "\nhand pebbles 4\n"),
                  "names no count of the hand: 'pebbles'");
    check_refused(changed(text, "\nhand stones 4\n", "\nhand stones 4 stones 4\n"), "names 'stones' twice");
    check_refused(changed(text, "\nhand stones 4\n", "\nhand stones\n"),
                  "value 2 of a line 'hand' is missing or out of range");
    check_refused(changed(text, "\nhand stones 4\n", "\n"), "expected 'hand'");
    check_refused(changed(changed(text, "evo-world 9", "evo-world 8"), "\nhand stones 4\n", "\n"),
                  "is not a movement and the ecology flow");
}

TEST_CASE("a world the hand released hunters into is stored with their count on the line 'hand' (#694)") {
    const evo::WorldSettings settings;
    evo::World world(settings, 2, founders(2));
    std::mt19937 random(7);
    const evo::Founder pack{evo::Brain::random(random, 0.6f), 1, evo::Role::hunter};
    REQUIRE(world.release_hunters({0, 0}, pack) == 3);
    for (int tick = 0; tick < 120; ++tick)
        world.tick();
    const auto text = stored(world);
    REQUIRE(text.starts_with("evo-world 9\n"));
    CHECK(text.find("\nhand hunters 3\n") != std::string::npos);
    const auto back = restored(text, settings);
    CHECK(back.tally().hand_hunters == 3);
    CHECK(stored(back) == text);
    CHECK(back.founders().size() == world.founders().size());
    evo::testing::restore_and_compare(world, settings, 30, [](bool same) { REQUIRE(same); });
}

TEST_CASE("a world in a drought is stored with the ticks it has left, and goes on as it would have (#694)") {
    const evo::WorldSettings settings;
    evo::World world(settings, 2, founders(2));
    REQUIRE(world.start_drought());
    for (int tick = 0; tick < 600; ++tick)
        world.tick();
    REQUIRE(world.drought_ticks() == 3000);
    const auto text = stored(world);
    REQUIRE(text.starts_with("evo-world 9\n"));
    CHECK(text.find("\nkinds glide pieces\n") != std::string::npos);
    CHECK(text.find("\nhand droughts 1 drought_ticks 3000\n") != std::string::npos);
    const auto back = restored(text, settings);
    CHECK(back.drought_ticks() == 3000);
    CHECK(back.tally().droughts == 1);
    CHECK(stored(back) == text);
    evo::testing::restore_and_compare(world, settings, 70, [](bool same) { REQUIRE(same); });
    CHECK(world.drought_ticks() == 0);
    CHECK(stored(world).find("\nhand droughts 1\n") != std::string::npos);

    check_refused(changed(text, "\nhand droughts 1 drought_ticks 3000\n", "\nhand drought_ticks 3000\n"),
                  "holds a drought that no hand started");
    check_refused(changed(text, "\nhand droughts 1 drought_ticks 3000\n",
                          "\nhand droughts 1 drought_ticks 3000 drought_ticks 3000\n"),
                  "names 'drought_ticks' twice");
}

TEST_CASE("a world whose bodies drift is stored as version 5, keeps them, and goes on (#650)") {
    evo::WorldSettings settings;
    settings.hunters = 4;
    settings.body_drift = 0.2f;
    auto given = founders(5);
    given[1].body = {.hue = 0.5f, .pattern = 0.25f};
    evo::World world(settings, 5, given);
    evo::testing::run(world, 600);
    REQUIRE(std::ranges::any_of(world.creatures(),
                                [](const evo::Creature &creature) { return creature.body != evo::Body{}; }));
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 5\n"));
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    CHECK(again.founders()[1].body == given[1].body);
    for (std::size_t index = 0; index < world.creatures().size(); ++index)
        CHECK(again.creatures()[index].body == world.creatures()[index].body);
    evo::testing::run(world, 600);
    evo::testing::run(again, 600);
    CHECK_MESSAGE(stored(again) == stored(world), "the restored world parted from the one that ran on");
    const auto line = text.find("\nf 1 0 0 0 ");
    REQUIRE(line != std::string::npos);
    const auto genes = line + std::string("\nf 1 0 0 0 ").size();
    auto wrong = text;
    wrong.replace(genes + 16, 8, "3fc00000");
    check_refused(wrong, "holds a gene of a body, a temperament or a mutation out of its range");
    auto short_body = text;
    short_body.erase(genes + 16, 16);
    const auto fewer = restored(short_body, settings);
    CHECK(fewer.founders()[1].body == evo::Body{});
}

TEST_CASE(
    "a world stored before bodies had genes reads with today's bodies and is written as it was (#650)") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    settings.settling = true;
    evo::World world(settings, 8, founders(8));
    evo::testing::run(world, 300);
    for (int hand = 0; hand < 4; ++hand)
        world.scatter_food({300, 300});
    const auto text = stored(world);
    REQUIRE(text.starts_with("evo-world 4\n"));
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    for (const auto &creature : again.creatures())
        CHECK(creature.body == evo::Body{});
    auto rules = settings;
    rules.body_drift = 0.1f;
    auto drifting = restored(text, rules);
    evo::testing::run(drifting, 600);
    evo::testing::run(again, 600);
    CHECK(stored(drifting).starts_with("evo-world 5\n"));
    CHECK(std::ranges::any_of(drifting.creatures(),
                              [](const evo::Creature &creature) { return creature.body != evo::Body{}; }));
    CHECK(std::ranges::all_of(again.creatures(),
                              [](const evo::Creature &creature) { return creature.body == evo::Body{}; }));
}

TEST_CASE("a world whose temperaments drift is stored as version 5, keeps them, and goes on (#650)") {
    evo::WorldSettings settings;
    settings.hunters = 4;
    settings.temperament_drift = 0.2f;
    settings.experience_rate = evo::experience_learning_rate;
    auto given = founders(6);
    given[1].temperament = {.boldness = 0.5f, .curiosity = 0.75f, .sociability = 2};
    evo::World world(settings, 6, given);
    evo::testing::run(world, 600);
    REQUIRE(std::ranges::any_of(world.creatures(), [&](const evo::Creature &creature) {
        return !evo::usual(creature.temperament) && creature.temperament != given[1].temperament;
    }));
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 5\n"));
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    CHECK(again.founders()[1].temperament == given[1].temperament);
    for (std::size_t index = 0; index < world.creatures().size(); ++index)
        CHECK(again.creatures()[index].temperament == world.creatures()[index].temperament);
    evo::testing::run(world, 600);
    evo::testing::run(again, 600);
    CHECK_MESSAGE(stored(again) == stored(world), "the restored world parted from the one that ran on");
    const auto line = text.find("\nf 1 0 0 0 ");
    REQUIRE(line != std::string::npos);
    const auto genes = line + std::string("\nf 1 0 0 0 ").size();
    constexpr std::size_t word = 8;
    REQUIRE(text.find(' ', genes) == genes + 7 * word);
    auto bodily = text;
    bodily.erase(genes + 4 * word, 3 * word);
    CHECK(restored(bodily, settings).founders()[1].temperament == evo::Temperament{});
    auto wrong = text;
    wrong.replace(genes + 5 * word, word, "3fc00000");
    check_refused(wrong, "holds a gene of a body, a temperament or a mutation out of its range");
}

TEST_CASE("a world whose mutation factors adapt is stored as version 5, keeps them, and goes on (#650)") {
    evo::WorldSettings settings;
    settings.hunters = 4;
    settings.mutation_adaptation = evo::evolved_mutation_adaptation;
    auto given = founders(6);
    given[1].mutation = {.chance = 2, .strength = 0.5f};
    evo::World world(settings, 6, given);
    evo::testing::run(world, 600);
    REQUIRE(std::ranges::any_of(world.creatures(), [&](const evo::Creature &creature) {
        return !evo::usual(creature.mutation) && creature.mutation != given[1].mutation;
    }));
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 5\n"));
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    CHECK(again.founders()[1].mutation == given[1].mutation);
    for (std::size_t index = 0; index < world.creatures().size(); ++index)
        CHECK(again.creatures()[index].mutation == world.creatures()[index].mutation);
    evo::testing::run(world, 600);
    evo::testing::run(again, 600);
    CHECK_MESSAGE(stored(again) == stored(world), "the restored world parted from the one that ran on");
    const auto line = text.find("\nf 1 0 0 0 ");
    REQUIRE(line != std::string::npos);
    const auto genes = line + std::string("\nf 1 0 0 0 ").size();
    constexpr std::size_t word = 8;
    REQUIRE(text.find(' ', genes) == genes + 9 * word);
    auto earlier = text;
    earlier.erase(genes + 7 * word, 2 * word);
    CHECK(restored(earlier, settings).founders()[1].mutation == evo::Mutation{});
    auto wrong = text;
    wrong.replace(genes + 8 * word, word, "41200000");
    check_refused(wrong, "holds a gene of a body, a temperament or a mutation out of its range");
}

TEST_CASE("an Evo snapshot restores the world, which goes on with the same fingerprints") {
    evo::WorldSettings settings;
    settings.hunters = 4;
    evo::World world(settings, 11, founders(11));
    evo::testing::run(world, 600);
    std::stringstream snapshot;
    evo::store_snapshot(snapshot, world);
    CHECK(snapshot.str().starts_with("kinetra-snapshot 1 evo 1 tick 600 fingerprint "));
    auto again = evo::restored_snapshot(snapshot, settings);
    CHECK(again.fingerprint() == world.fingerprint());
    for (int tick = 0; tick < 300; ++tick) {
        world.tick();
        again.tick();
        if (tick % 50 == 49)
            REQUIRE(again.fingerprint() == world.fingerprint());
    }
    std::istringstream stored_text(snapshot.str());
    CHECK(evo::restored_snapshot(stored_text, settings).fingerprint() != world.fingerprint());
}

TEST_CASE("an Evo snapshot refuses another kind and a world that is not the one stored") {
    evo::World world(evo::testing::bare(3, 1), 5, founders(5));
    evo::testing::run(world, 100);
    std::ostringstream out;
    evo::store_snapshot(out, world);
    const auto text = out.str();
    const auto refused = [](const std::string &snapshot) {
        std::istringstream in(snapshot);
        return evo::restored_snapshot(in, {});
    };
    CHECK_THROWS_WITH_AS(refused(changed(text, " evo 1 ", " i4sim 1 ")), doctest::Contains("not of evo"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(refused(changed(text, " evo 1 ", " evo 2 ")), doctest::Contains("version 2"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(refused(changed(text, " tick 100 fingerprint ", " tick 100 fingerprint f")),
                         doctest::Contains("fingerprint"), std::runtime_error);
    CHECK_THROWS_AS(refused(stored(world)), std::runtime_error);
}

TEST_CASE("an Evo snapshot of a new world restores before its first tick and goes on alike") {
    evo::WorldSettings settings;
    settings.hunters = 2;
    evo::World world(settings, 21, founders(21));
    std::stringstream snapshot;
    evo::store_snapshot(snapshot, world);
    const auto header = kinetra::read_snapshot_header(snapshot, evo::snapshot_kind);
    CHECK(header.version == evo::snapshot_version);
    CHECK(header.tick == 0);
    CHECK(header.fingerprint == world.fingerprint());
    snapshot.seekg(0);
    auto again = evo::restored_snapshot(snapshot, settings);
    CHECK(stored(again) == stored(world));
    for (int tick = 0; tick < 200; ++tick) {
        world.tick();
        again.tick();
    }
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a stored world switches off what the SYSTEMS rows switch, and no system the world cannot run "
          "without (#1203)") {
    evo::WorldSettings settings;
    settings.settling = true;
    evo::World world(settings, 2, founders(2));
    evo::testing::run(world, 120);
    std::string every;
    for (const auto &system : evo::tick_systems) {
        if (!system.row)
            continue;
        const auto off = " off " + kinetra::system_name(system);
        CAPTURE(off);
        every += off;
        auto switched = world;
        switched.tick_pipeline().disable(system.index);
        const auto text = stored(switched);
        REQUIRE(text.find("\nrules" + off + "\n") != std::string::npos);
        auto again = restored(text, settings);
        evo::testing::run(switched, 60);
        evo::testing::run(again, 60);
        CHECK(stored(again) == stored(switched));
    }
    auto still = world;
    for (const auto &system : evo::tick_systems)
        if (system.row)
            still.tick_pipeline().disable(system.index);
    const auto text = stored(still);
    REQUIRE(text.find("\nrules" + every + "\n") != std::string::npos);
    auto again = restored(text, settings);
    evo::testing::run(again, 60);
    CHECK(again.ticks() == world.ticks() + 60);

    for (const auto &system : evo::tick_systems) {
        if (system.row)
            continue;
        const auto name = kinetra::system_name(system);
        CAPTURE(name);
        const auto reason = "switches off a system the world cannot run without: '" + name + "'";
        check_refused(changed(text, every, " off " + name), reason);
        check_refused(changed(text, every, every + " off " + name), reason);
        std::ostringstream snapshot;
        evo::store_snapshot(snapshot, world);
        std::istringstream in(changed(snapshot.str(), stored(world), changed(text, every, " off " + name)));
        CHECK_THROWS_WITH_AS(evo::restored_snapshot(in, settings), doctest::Contains(reason.c_str()),
                             std::runtime_error);
    }
}
