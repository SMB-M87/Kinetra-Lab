#include "evo/code.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <iterator>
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
    auto changed = code;
    changed[40] = changed[40] == 'A' ? 'B' : 'A';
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
    CHECK(evo::line_report(late.lines()[0], world) == "Yara's line had died out before this run began");
    CHECK(world.admit_line(graduate(), "Zed") == tribe + 1);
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
