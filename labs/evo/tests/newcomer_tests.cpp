#include "evo/code.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string stored(const evo::World &world) {
    std::ostringstream text;
    world.store(text);
    return text.str();
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules = {}) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

evo::Founder graduate() {
    auto founder = evo::graduate_founders(evo::stored_schools()).front();
    founder.role = evo::Role::grazer;
    return founder;
}

std::string code_of(const evo::Founder &founder) {
    return evo::encode(founder.brain, founder.role, founder.body, founder.temperament, founder.mutation);
}

std::vector<evo::Creature> of_tribe(const evo::World &world, std::uint8_t tribe) {
    std::vector<evo::Creature> found;
    std::ranges::copy_if(world.creatures(), std::back_inserter(found),
                         [tribe](const evo::Creature &creature) { return creature.tribe == tribe; });
    return found;
}

void refused(evo::World &world, const evo::Founder &founder, const std::string &name, const char *reason) {
    const auto before = stored(world);
    INFO(reason);
    CHECK_THROWS_WITH_AS(world.admit_line(founder, name), doctest::Contains(reason), std::invalid_argument);
    CHECK(stored(world) == before);
}

evo::Founder heavy(evo::BrainKind kind, float weight) {
    std::vector<float> genome(evo::gene_count_of(kind));
    for (std::size_t gene = 0; gene < genome.size(); ++gene)
        genome[gene] = gene % 3 == 0 ? -weight : weight;
    return {evo::Brain(kind, std::move(genome)), 0, evo::Role::grazer};
}

void swap_once(std::string &text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
}
}

TEST_CASE("a creature's file is a name and its code, and a bare code gets a name of its own (#615)") {
    const auto founder = graduate();
    const auto code = code_of(founder);
    const auto read = evo::read_newcomer("  Yara II \n" + code + "\r\n");
    CHECK(read.name == "Yara II");
    CHECK(read.code == code);
    CHECK(read.founder.role == evo::Role::grazer);
    CHECK(code_of(read.founder) == code);
    CHECK(evo::send_command(read) == "send Yara_II " + code);

    const auto bare = evo::read_newcomer(code);
    CHECK(bare.name.starts_with("Newcomer"));
    CHECK(bare.name == evo::read_newcomer("\n" + code).name);
    CHECK(bare.name == evo::read_newcomer("\xEF\xBB\xBF" + code).name);
    CHECK(evo::read_newcomer("<b>EVO1-Zed_&;</b> " + code).name == "bEVO1-Zedb");
    CHECK(evo::read_newcomer(std::string(300, 'a') + ' ' + code).name == std::string(24, 'a'));
    CHECK(evo::read_newcomer("EVO1- " + code).name == "EVO1-");

    std::string wrapped = "Yara ";
    for (std::size_t at = 0; at < code.size(); at += 60)
        wrapped += code.substr(at, 60) + '\n';
    CHECK(evo::read_newcomer(wrapped).code == code);

    auto world = evo::stored_open_world();
    const auto *best = evo::most_children(world.creatures(), evo::Role::grazer);
    REQUIRE(best);
    const auto text = evo::newcomer_text("Yara", *best);
    CHECK(text.size() < evo::newcomer_text_limit);
    CHECK(evo::read_newcomer(text).name == "Yara");
    auto mind = *best;
    mind.brain = mind.brain.as(evo::BrainKind::mind);
    CHECK(evo::newcomer_text(std::string(24, 'a'), mind).size() < evo::newcomer_text_limit);
}

TEST_CASE("a damaged, oversized or hostile file is refused with its reason (#615)") {
    const auto founder = graduate();
    const auto code = code_of(founder);
    const auto says = [](const std::string &text, const char *reason) {
        INFO(reason);
        CHECK_THROWS_WITH_AS(evo::read_newcomer(text), doctest::Contains(reason), std::invalid_argument);
    };
    says("", "holds no creature code");
    says("Yara", "holds no creature code");
    says("YaraEVO1-", "holds no creature code");
    says(std::string(evo::newcomer_text_limit, ' ') + code, "at most 4096 bytes");
    says("Yara " + code.substr(0, code.size() - 5), "Invalid creature code");
    const auto changed = code.substr(0, 40) + (code.at(40) == 'A' ? 'B' : 'A') + code.substr(41);
    says("Yara " + changed, "checksum");
    auto hunter = founder;
    hunter.role = evo::Role::hunter;
    says("Yara " + code_of(hunter), "only a grazer walks in");
    says("Yara " + code_of(heavy(evo::BrainKind::reflex, 1e30f)), "a weight beyond");
}

TEST_CASE("the creature with the most children leaves a run, a grazer when one is asked for (#615)") {
    std::vector<evo::Creature> creatures(4);
    creatures[0].role = evo::Role::hunter;
    creatures[0].children = 9;
    creatures[1].children = 2;
    creatures[2].children = 5;
    creatures[3].children = 5;
    CHECK(evo::most_children(creatures) == &creatures[0]);
    CHECK(evo::most_children(creatures, evo::Role::grazer) == &creatures[2]);
    CHECK(evo::most_children({}) == nullptr);
}

TEST_CASE("a line walks into the open world as eight of a tribe of their own, outside its camps (#615)") {
    auto world = evo::stored_open_world();
    const auto before = world.creatures().size();
    const auto rescued = world.tally().rescued;
    CHECK_FALSE(world.tally().touched());
    const auto founder = graduate();
    const auto tribe = world.admit_line(founder, "Yara");
    CHECK(tribe == 4);
    const auto family = of_tribe(world, tribe);
    REQUIRE(family.size() == evo::newcomer_count);
    CHECK(world.creatures().size() == before + evo::newcomer_count);
    CHECK(world.tally().newcomers == evo::newcomer_count);
    CHECK(world.tally().rescued == rescued);
    CHECK(world.tally().touched());
    REQUIRE(world.arrivals()[0]);
    CHECK(world.arrivals()[0]->name == "Yara");
    CHECK(world.arrivals()[0]->tick == world.ticks());
    CHECK(world.arrivals()[0]->first == family.front().id);
    const auto &settings = world.settings();
    for (const auto &each : family) {
        CHECK(each.brain.genome() == founder.brain.genome());
        CHECK(each.role == evo::Role::grazer);
        CHECK(each.know_how == 0);
        CHECK(world.bounds().overlaps({each.position, each.position}));
        for (const auto &camp : world.camps())
            CHECK(kinetra::distance(each.position, camp.center) > settings.camp_radius);
    }
    CHECK(std::ranges::none_of(world.founders(),
                               [tribe](const evo::Founder &each) { return each.tribe == tribe; }));
}

TEST_CASE("the same creature, world and moment give the same run, also through a stored world (#615)") {
    const auto text = evo::newcomer_text("Yara II", evo::stored_open_world().creatures().front());
    const auto newcomer = evo::read_newcomer(text);
    auto first = evo::stored_open_world(), second = evo::stored_open_world();
    first.admit_line(newcomer.founder, newcomer.name);
    second.admit_line(newcomer.founder, newcomer.name);
    for (int tick = 0; tick < 120; ++tick) {
        first.tick();
        second.tick();
    }
    CHECK(first.fingerprint() == second.fingerprint());
    const auto kept = stored(first);
    CHECK(kept.find(" newcomers 8 newcomer_4 ") != std::string::npos);
    CHECK(kept.find(" Yara_II\n") != std::string::npos);
    auto back = restored(kept);
    CHECK(stored(back) == kept);
    CHECK(back.arrivals()[0]->name == "Yara II");
    for (int tick = 0; tick < 120; ++tick) {
        first.tick();
        back.tick();
    }
    CHECK(back.fingerprint() == first.fingerprint());
}

TEST_CASE("a newcomer's line and the bodies of the dead go through one stored world together (#615, #637)") {
    evo::WorldSettings rules;
    rules.carcasses.on = true;
    auto world = restored(stored(evo::stored_open_world()), rules);
    world.admit_line(graduate(), "Yara II");
    const auto creatures = world.creatures();
    const auto young = std::ranges::find_if(creatures, [&](const evo::Creature &creature) {
        return evo::youth_of(creature, world.settings()) < 1;
    });
    REQUIRE(young != creatures.end());
    const auto child = young->id, newcomer = creatures.back().id;
    REQUIRE(creatures.back().tribe == evo::first_newcomer_tribe);
    world = evo::testing::with_last_days(
        world, {{static_cast<std::size_t>(young - creatures.begin()), evo::Cause::starved},
                {creatures.size() - 1, evo::Cause::aged}});
    world.tick();
    REQUIRE(world.carcasses() != nullptr);
    const auto lying = world.carcasses()->lying();
    const auto of_child = std::ranges::find(lying, child, &evo::Carcass::id),
               of_newcomer = std::ranges::find(lying, newcomer, &evo::Carcass::id);
    REQUIRE(of_child != lying.end());
    REQUIRE(of_newcomer != lying.end());
    CHECK(of_child->shown < of_child->grown);
    CHECK(of_newcomer->tribe == evo::first_newcomer_tribe);
    CHECK(of_newcomer->shown == of_newcomer->grown);
    const auto text = stored(world);
    CHECK(text.find(" Yara_II\n") != std::string::npos);
    CHECK(text.find("\ncarcasses " + std::to_string(lying.size()) + '\n') != std::string::npos);
    evo::testing::restore_and_compare(world, {}, 3, [](bool holds) { REQUIRE(holds); });
    REQUIRE(world.arrivals()[0]);
    CHECK(world.arrivals()[0]->name == "Yara II");
}

TEST_CASE("a stored world with a damaged arrival is refused (#615)") {
    auto world = evo::stored_open_world();
    CHECK(stored(world).find("newcomer") == std::string::npos);
    world.admit_line(graduate(), "Yara");
    const auto text = stored(world);
    const auto &arrival = *world.arrivals()[0];
    const auto said =
        "newcomer_4 " + std::to_string(arrival.tick) + ' ' + std::to_string(arrival.first) + " Yara";
    const auto says = [&](const std::string &to, const char *reason) {
        auto damaged = text;
        swap_once(damaged, said, to);
        INFO(to);
        CHECK_THROWS_WITH(restored(damaged), doctest::Contains(reason));
    };
    says("newcomer_4 1 1 Ya/ra", "is no name of a newcomer");
    says("newcomer_4 1 1", "is no name of a newcomer");
    says("newcomer_4 1 1 _Yara", "is no name of a newcomer");
    says("newcomer_4 18446744073709551615 1 Yara", "missing or out of range");
    says("newcomer_8 1 1 Yara", "names no count of the hand");
    says(said + ' ' + said, "names 'newcomer_4' twice");
    says("", "without their arrival");

    const auto at = "newcomer_4 " + std::to_string(arrival.tick) + ' ';
    const auto native = std::ranges::find_if(
        world.creatures(), [](const evo::Creature &creature) { return creature.tribe != 4; });
    REQUIRE(native != world.creatures().end());
    says(at + std::to_string(native->id) + " Yara", "did not walk in as the first of 'newcomer_4'");
    says(at + std::to_string(arrival.first + 1) + " Yara", "did not walk in as the first of 'newcomer_4'");
    says(at + "4294967295 Yara", "did not walk in as the first of 'newcomer_4'");
}

TEST_CASE("four lines walk in, and a fifth, a hunter, a mind or a full world is refused unchanged (#615)") {
    auto world = evo::stored_open_world();
    const auto founder = graduate();
    auto hunter = founder;
    hunter.role = evo::Role::hunter;
    refused(world, hunter, "Yara", "only a grazer");
    refused(world, founder, "", "its name");
    refused(world, founder, "Ya_ra", "its name");
    refused(world, heavy(evo::BrainKind::mind, 1), "Yara", "A mind cannot found a world of reflex brains");
    for (std::uint8_t line = 0; line < evo::newcomer_lines; ++line)
        CHECK(world.admit_line(founder, "Yara") == 4 + line);
    refused(world, founder, "Yara", "no tribe left");

    evo::WorldSettings full;
    full.population_limit = static_cast<int>(evo::stored_open_world().creatures().size()) + 7;
    auto crowded = evo::stored_open_world(full);
    refused(crowded, founder, "Yara", "no room for 8 more");
}

TEST_CASE("a world that tells one line refuses a second, unchanged and also once stored (#615)") {
    std::vector<evo::WorldSettings> told{evo::one_line_settings(), evo::river_settings()};
    for (const auto start : {evo::Region::meadow, evo::Region::maze, evo::Region::rift, evo::Region::river})
        told.push_back(evo::regions_settings(start));
    const std::vector<evo::Founder> founders{graduate()};
    for (const auto &settings : told) {
        evo::World world(settings, 3, founders);
        refused(world, graduate(), "Yara", "tells the story of one line");
        auto again = restored(stored(world), settings);
        refused(again, graduate(), "Yara", "tells the story of one line");
    }
}

TEST_CASE("the heaviest brain a file may hold leaves every creature at a finite place (#615)") {
    for (const auto kind : {evo::BrainKind::reflex, evo::BrainKind::mind}) {
        const auto newcomer =
            evo::read_newcomer("Yara " + code_of(heavy(kind, 0.99f * evo::newcomer_weight_limit)));
        evo::WorldSettings rules;
        rules.brain_kind = kind;
        rules.imitation_rate = 0.03f;
        rules.experience_rate = 0.01f;
        rules.reward_rate = kind == evo::BrainKind::mind ? 0.05f : 0.f;
        auto world = evo::stored_open_world(rules);
        world.admit_line(newcomer.founder, newcomer.name);
        for (int tick = 0; tick < 3600; ++tick)
            world.tick();
        for (const auto &creature : world.creatures()) {
            REQUIRE(std::isfinite(creature.position.x));
            REQUIRE(std::isfinite(creature.position.y));
            REQUIRE(std::isfinite(creature.energy));
            REQUIRE(std::ranges::all_of(creature.learned.genome(),
                                        [](float gene) { return std::isfinite(gene); }));
        }
        const auto text = stored(world);
        CHECK(stored(restored(text, rules)) == text);
    }
}

TEST_CASE("a line is followed to its end, and a dead line stays dead while the world goes on (#615)") {
    evo::WorldSettings rules;
    rules.lifespan = 20;
    auto world = evo::stored_open_world(rules);
    evo::NewcomerWatch watch;
    watch.observe(world);
    CHECK(watch.lines().empty());
    auto still = heavy(evo::BrainKind::reflex, 0);
    const auto tribe = world.admit_line(still, "Yara");
    watch.observe(world);
    REQUIRE(watch.lines().size() == 1);
    CHECK(watch.lines()[0].living == 8);
    CHECK(evo::line_report(watch.lines()[0], world).starts_with("Yara's line: 8 live after 0 min 0 s"));
    for (int tick = 0; tick < 60 * 120 && !watch.lines()[0].ended; ++tick) {
        world.tick();
        watch.observe(world);
    }
    REQUIRE(watch.lines()[0].ended);
    CHECK(watch.lines()[0].most == 8);
    CHECK_FALSE(watch.lines()[0].lasted);
    CHECK(evo::line_report(watch.lines()[0], world).starts_with("Yara's line died out after "));
    const auto rescued = world.tally().rescued;
    for (int tick = 0; tick < 60 * 60; ++tick)
        world.tick();
    CHECK(world.tally().rescued > rescued);
    CHECK(of_tribe(world, tribe).empty());
    evo::NewcomerWatch late;
    late.observe(world);
    REQUIRE(late.lines().size() == 1);
    CHECK(evo::line_report(late.lines()[0], world) ==
          "Yara's line (tribe 4) had died out before this run began");
    CHECK(world.admit_line(graduate(), "Zed") == tribe + 1);
}

TEST_CASE("the first of a line carries its name, then the one here longest, also after a restore (#615)") {
    evo::WorldSettings rules;
    rules.lifespan = 20;
    auto world = evo::stored_open_world(rules);
    CHECK(evo::name_bearer(world, 4) == nullptr);
    const auto tribe = world.admit_line(graduate(), "Yara");
    const auto first = world.arrivals()[0]->first;
    REQUIRE(evo::name_bearer(world, tribe));
    CHECK(evo::name_bearer(world, tribe)->id == first);
    CHECK(evo::carried_name(world, first) == "Yara");
    CHECK(evo::carried_name(world, first + 1).empty());
    CHECK(evo::carried_name(world, world.creatures().front().id).empty());
    std::uint32_t bearer = first;
    int passed = 0;
    for (int tick = 0; tick < 60 * 120 && passed < 3; ++tick) {
        world.tick();
        const auto *now = evo::name_bearer(world, tribe);
        REQUIRE(now);
        if (now->id == bearer)
            continue;
        ++passed;
        CHECK(now->id > bearer);
        bearer = now->id;
        for (const auto &creature : of_tribe(world, tribe))
            CHECK(creature.id >= bearer);
        const auto again = restored(stored(world), rules);
        REQUIRE(evo::name_bearer(again, tribe));
        CHECK(evo::name_bearer(again, tribe)->id == bearer);
        CHECK(evo::carried_name(again, bearer) == "Yara");
    }
    CHECK(passed == 3);
}

TEST_CASE("a watched line tells its end once: when it lasts, or when it dies out before that (#615)") {
    evo::WorldSettings rules;
    rules.lifespan = 5;
    auto text = stored(evo::stored_open_world(rules));
    swap_once(text, "\nticks 36000\n", "\nticks 360000\n");
    auto world = restored(text, rules);
    const auto still = heavy(evo::BrainKind::reflex, 0);
    for (const char *name : {"Yara", "Zed", "Sami"})
        world.admit_line(still, name);
    text = stored(world);
    swap_once(text, "newcomer_4 360000", "newcomer_4 252030");
    swap_once(text, "newcomer_5 360000", "newcomer_5 252000");
    world = restored(text, rules);
    evo::NewcomerWatch watch;
    watch.observe(world);
    CHECK_MESSAGE(watch.untold() == nullptr, "Zed's thirty minutes were over before anyone watched");
    const auto over = [&] {
        return std::ranges::all_of(watch.lines(), [](const auto &line) { return line.ended.has_value(); });
    };
    for (int tick = 0; tick < 60 * 60 && !over(); ++tick) {
        world.tick();
        watch.observe(world);
    }
    REQUIRE(over());
    REQUIRE(watch.untold());
    CHECK(watch.untold()->line.arrival.name == "Yara");
    CHECK(watch.untold()->lasted());
    CHECK(watch.untold()->tick == 360'030);
    CHECK(watch.untold()->line.watched == 360'000);
    CHECK(watch.untold()->line.living == 8);
    watch.tell();
    REQUIRE(watch.untold());
    CHECK(watch.untold()->line.arrival.name == "Sami");
    CHECK_FALSE(watch.untold()->lasted());
    CHECK(watch.untold()->tick == watch.lines()[2].ended);
    CHECK(watch.untold()->line.most == 8);
    watch.tell();
    CHECK(watch.untold() == nullptr);
    watch.tell();
    evo::NewcomerWatch late;
    late.observe(world);
    world.tick();
    late.observe(world);
    CHECK_MESSAGE(late.untold() == nullptr, "a line dead or done when the world is loaded stays silent");
}

TEST_CASE("a line that lives thirty minutes has lasted (#615)") {
    auto later = stored(evo::stored_open_world());
    swap_once(later, "\nticks 36000\n", "\nticks 360000\n");
    auto world = restored(later);
    world.admit_line(graduate(), "Yara");
    const auto text = stored(world);
    const auto &arrival = *world.arrivals()[0];
    REQUIRE(arrival.tick == 360'000);
    const auto at = [&](std::uint64_t ago) {
        auto older = text;
        swap_once(older, "newcomer_4 " + std::to_string(arrival.tick),
                  "newcomer_4 " + std::to_string(arrival.tick - ago));
        const auto aged = restored(older);
        evo::NewcomerWatch watch;
        watch.observe(aged);
        return watch.lines()[0].lasted;
    };
    CHECK_FALSE(at(107'990));
    CHECK(at(108'000));
}

TEST_CASE(
    "a name with spaces and hyphens reaches the world whole through a command and a stored world (#615)") {
    const auto sent = evo::read_newcomer("Anne-Marie de 2e " + code_of(graduate()));
    REQUIRE(sent.name == "Anne-Marie de 2e");
    const auto command = evo::send_command(sent);
    const auto word = command.substr(5, command.find(' ', 5) - 5);
    CHECK(word.find(' ') == std::string::npos);
    CHECK(evo::newcomer_of_word(word) == sent.name);
    auto world = evo::stored_open_world();
    world.admit_line(sent.founder, sent.name);
    const auto back = restored(stored(world));
    REQUIRE(back.arrivals()[0]);
    CHECK(back.arrivals()[0]->name == "Anne-Marie de 2e");
}

TEST_CASE("a file of 4096 bytes is read, and one byte more is refused (#615)") {
    const auto code = code_of(graduate());
    const auto padded = [&](std::size_t bytes) {
        return "Yara" + std::string(bytes - 4 - code.size(), ' ') + code;
    };
    CHECK(evo::read_newcomer(padded(4096)).name == "Yara");
    CHECK_THROWS_WITH_AS(evo::read_newcomer(padded(4097)), doctest::Contains("at most 4096 bytes"),
                         std::invalid_argument);
}

TEST_CASE("one weight past a million is refused whichever its sign or place, one below is not (#615)") {
    for (const auto kind : {evo::BrainKind::reflex, evo::BrainKind::mind})
        for (const std::size_t gene : {std::size_t{0}, evo::gene_count_of(kind) - 1})
            for (const float sign : {-1.f, 1.f}) {
                const auto text = [&](float weight) {
                    std::vector<float> genome(evo::gene_count_of(kind));
                    genome[gene] = sign * weight;
                    return "Yara " + code_of({evo::Brain(kind, std::move(genome)), 0, evo::Role::grazer});
                };
                INFO(gene, " ", sign);
                CHECK_NOTHROW(evo::read_newcomer(text(0.99e6f)));
                CHECK_THROWS_WITH_AS(evo::read_newcomer(text(1.01e6f)), doctest::Contains("weight beyond"),
                                     std::invalid_argument);
            }
}

TEST_CASE("all eight newcomers have the body, temperament and mutation of the creature sent (#615)") {
    auto founder = graduate();
    founder.body = {1.5f, 2, 0.25f, 0.5f};
    founder.temperament.boldness = 1.5f;
    founder.temperament.curiosity = 0.5f;
    founder.temperament.sociability = 0.75f;
    founder.mutation = {2, 0.5f};
    const auto sent = evo::read_newcomer("Yara " + code_of(founder));
    auto world = evo::stored_open_world();
    const auto family = of_tribe(world, world.admit_line(sent.founder, sent.name));
    REQUIRE(family.size() == 8);
    for (const auto &each : family) {
        CHECK(each.body == founder.body);
        CHECK(each.temperament.boldness == 1.5f);
        CHECK(each.temperament.curiosity == 0.5f);
        CHECK(each.temperament.sociability == 0.75f);
        CHECK(each.mutation == founder.mutation);
        CHECK(each.generation == 0);
        CHECK(each.parent == each.id);
    }
}

TEST_CASE("a line walks into a world with exactly eight places left (#615)") {
    evo::WorldSettings rules;
    rules.population_limit = static_cast<int>(evo::stored_open_world().creatures().size()) + 8;
    auto world = evo::stored_open_world(rules);
    CHECK(world.admit_line(graduate(), "Yara") == 4);
    CHECK(world.creatures().size() == static_cast<std::size_t>(rules.population_limit));
    refused(world, graduate(), "Zed", "no room for 8 more");
}

TEST_CASE("a newcomer takes the first number that no tribe of the world has (#615)") {
    auto settings = evo::testing::bare(2, 0);
    settings.half_extents = {60, 60};
    auto native = graduate();
    native.tribe = 4;
    auto other = native;
    other.tribe = 6;
    const std::vector<evo::Founder> founders{native, other};
    evo::World world(settings, 3, founders);
    REQUIRE(of_tribe(world, 4).size() == 1);
    REQUIRE(of_tribe(world, 6).size() == 1);
    CHECK(world.admit_line(graduate(), "Yara") == 5);
    CHECK(world.admit_line(graduate(), "Zed") == 7);
    CHECK(of_tribe(world, 4).size() == 1);
    CHECK(of_tribe(world, 6).size() == 1);
    refused(world, graduate(), "Ada", "no tribe left");
    evo::NewcomerWatch watch;
    watch.observe(world);
    REQUIRE(watch.lines().size() == 2);
    CHECK(watch.lines()[0].tribe == 5);
    CHECK(watch.lines()[0].arrival.name == "Yara");
    CHECK(watch.lines()[0].living == 8);
    CHECK(watch.lines()[1].tribe == 7);
    CHECK(watch.lines()[1].arrival.name == "Zed");
    CHECK(watch.lines()[1].living == 8);
}

TEST_CASE("a release that admits its schools' graduates leaves a newcomer's line as it was (#615)") {
    evo::WorldSettings rules;
    rules.lifespan = 1;
    auto world = evo::stored_open_world(rules);
    while (!world.creatures().empty() && world.ticks() < 36'000 + 60 * 60)
        world.tick();
    const auto tribe = world.admit_line(graduate(), "Yara");
    const auto line = of_tribe(world, tribe);
    REQUIRE(line.size() == 8);
    const auto newcomers = world.tally().newcomers;
    CHECK(evo::admit_release_graduates(world) > 0);
    const auto after = of_tribe(world, tribe);
    REQUIRE(after.size() == 8);
    for (std::size_t member = 0; member < after.size(); ++member)
        CHECK(after[member].id == line[member].id);
    CHECK(world.tally().newcomers == newcomers);
    CHECK(world.arrivals()[0]->name == "Yara");
}

TEST_CASE("a line that lasted and then died out is still told as lasted, each line by its own clock (#615)") {
    evo::WorldSettings rules;
    rules.lifespan = 5;
    auto text = stored(evo::stored_open_world(rules));
    swap_once(text, "\nticks 36000\n", "\nticks 360000\n");
    auto world = restored(text, rules);
    const auto still = heavy(evo::BrainKind::reflex, 0);
    world.admit_line(still, "Yara");
    world.admit_line(still, "Zed");
    text = stored(world);
    swap_once(text, "newcomer_4 360000", "newcomer_4 252000");
    world = restored(text, rules);
    evo::NewcomerWatch watch;
    watch.observe(world);
    REQUIRE(watch.lines().size() == 2);
    CHECK(watch.lines()[0].lasted);
    CHECK_FALSE(watch.lines()[1].lasted);
    CHECK(evo::line_report(watch.lines()[0], world) ==
          "Yara's line: 8 live after 30 min 0 s (tribe 4; in this run most 8, generation 0): it lasted");
    CHECK(evo::line_report(watch.lines()[1], world) ==
          "Zed's line: 8 live after 0 min 0 s (tribe 5; in this run most 8, generation 0): not yet the 30 "
          "min it must last");
    const auto over = [&] { return watch.lines()[0].ended && watch.lines()[1].ended; };
    for (int tick = 0; tick < 60 * 60 && !over(); ++tick) {
        world.tick();
        watch.observe(world);
    }
    REQUIRE(over());
    const auto first = evo::line_report(watch.lines()[0], world),
               second = evo::line_report(watch.lines()[1], world);
    CHECK(first.starts_with("Yara's line died out after 30 min "));
    CHECK(first.ends_with(": it lasted"));
    CHECK(second.starts_with("Zed's line died out after 0 min "));
    CHECK(second.find("lasted") == std::string::npos);
    evo::testing::run(world, 120);
    watch.observe(world);
    CHECK(evo::line_report(watch.lines()[0], world) == first);
}

TEST_CASE("a sent mind with random signs on huge weights and genes at their ends breaks nothing (#615)") {
    for (const std::uint32_t seed : {1u, 2u, 3u}) {
        std::mt19937 random(seed);
        std::vector<float> genome(evo::gene_count_of(evo::BrainKind::mind));
        for (auto &gene : genome)
            gene = random() % 2 == 0 ? -0.99e6f : 0.99e6f;
        evo::Founder founder{evo::Brain(evo::BrainKind::mind, std::move(genome)), 0, evo::Role::grazer};
        founder.body.size = evo::size_range[seed % 2];
        founder.body.elongation = evo::elongation_range[1];
        founder.mutation = {evo::mutation_range[1], evo::mutation_range[1]};
        evo::WorldSettings rules;
        rules.brain_kind = evo::BrainKind::mind;
        rules.imitation_rate = 0.03f;
        rules.experience_rate = 0.01f;
        rules.reward_rate = 0.05f;
        auto world = evo::stored_open_world(rules);
        const auto sent = evo::read_newcomer("Yara " + code_of(founder));
        world.admit_line(sent.founder, sent.name);
        evo::testing::run(world, 900);
        INFO(seed);
        for (const auto &creature : world.creatures()) {
            REQUIRE(std::isfinite(creature.position.x));
            REQUIRE(std::isfinite(creature.position.y));
            REQUIRE(std::isfinite(creature.energy));
            REQUIRE(std::ranges::all_of(creature.learned.genome(),
                                        [](float gene) { return std::isfinite(gene); }));
            REQUIRE(std::ranges::all_of(creature.mind.units, [](float unit) { return std::isfinite(unit); }));
        }
    }
}

TEST_CASE("a line whose eight die in one tick has died out while their bodies lie, and the next line gets "
          "another number (#615, #637)") {
    evo::WorldSettings rules;
    rules.ground.mode = evo::GroundMode::on;
    rules.carcasses.on = true;
    auto world = restored(stored(evo::stored_open_world()), rules);
    world.admit_line(graduate(), "Yara");
    std::vector<evo::testing::LastDay> ends;
    for (std::size_t index = world.creatures().size() - evo::newcomer_count; index < world.creatures().size();
         ++index)
        ends.push_back({index, evo::Cause::aged});
    world = evo::testing::with_last_days(world, ends);
    evo::NewcomerWatch watch;
    watch.observe(world);
    world.tick();
    watch.observe(world);
    const auto of_line = [&] {
        return std::ranges::count(world.carcasses()->lying(), evo::first_newcomer_tribe,
                                  &evo::Carcass::tribe);
    };
    CHECK(of_line() == evo::newcomer_count);
    REQUIRE(watch.lines().size() == 1);
    CHECK(watch.lines()[0].living == 0);
    CHECK(watch.lines()[0].ended == world.ticks());
    REQUIRE(watch.untold());
    CHECK_FALSE(watch.untold()->lasted());

    world = restored(stored(world));
    CHECK(of_line() == evo::newcomer_count);
    evo::NewcomerWatch later;
    later.observe(world);
    CHECK(later.untold() == nullptr);
    CHECK(world.admit_line(graduate(), "Zed") == evo::first_newcomer_tribe + 1);
    CHECK(of_line() == evo::newcomer_count);
    later.observe(world);
    REQUIRE(later.lines().size() == 2);
    CHECK(later.lines()[0].living == 0);
    CHECK(later.lines()[1].living == evo::newcomer_count);
}
