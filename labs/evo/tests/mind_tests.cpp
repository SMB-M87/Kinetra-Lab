// The mind (#651, step 1): a brain of continuous-time recurrent units, its exact conversion
// from a reflex brain, and the formats that keep it.
#include "evo/archive.h"
#include "evo/brain.h"
#include "evo/code.h"
#include "evo/genes.h"
#include "evo/trials.h"
#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/random.h>

#include <bit>
#include <cmath>
#include <cstdint>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using evo::BrainKind;
using evo::testing::run;

evo::Senses random_senses(std::mt19937 &random) {
    evo::Senses senses;
    for (auto &sense : senses)
        sense = kinetra::uniform_signed_unit(random);
    return senses;
}

/// A mind that has evolved: random weights, recurrent weights and time constants from 1 to 11
/// (genes from 0 to 0.4).
evo::Brain grown_mind(std::uint32_t seed) {
    std::mt19937 random(seed);
    auto genes = evo::Brain::random(random, 0.6f).as(BrainKind::mind).genome();
    for (std::size_t gene = evo::mind::temperament; gene < evo::mind::times; ++gene)
        genes[gene] = kinetra::uniform_signed_unit(random) * 0.4f;
    for (std::size_t gene = evo::mind::times; gene < evo::mind::count; ++gene)
        genes[gene] = 0.4f * kinetra::uniform_unit(random);
    return {BrainKind::mind, std::move(genes)};
}

/// The founders of the recorded meadow of world_tests.cpp, wanderers(seed).
std::vector<evo::Founder> wanderers(std::uint32_t seed) {
    std::mt19937 random(seed);
    return {{evo::Brain::random(random, 0.6f), 3}};
}

/// What a world does, without its genes: where each creature is and goes, what it holds,
/// sensed and decided, and the food.
std::uint64_t lived(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    for (const auto &creature : world.creatures()) {
        hash.add(creature.position);
        hash.add(creature.velocity);
        hash.add(creature.energy);
        hash.add(creature.action.forward);
        hash.add(creature.action.left);
        hash.add(creature.action.call);
        for (const float sense : creature.felt)
            hash.add(sense);
        hash.add(std::uint64_t{creature.id});
    }
    for (const auto piece : world.food())
        hash.add(piece);
    hash.add(world.tally().births);
    hash.add(world.tally().eaten);
    return hash.value();
}

/// lived(), the genes of every brain and every mind's state.
std::uint64_t mind_fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    hash.add(lived(world));
    for (const auto &creature : world.creatures()) {
        for (const float gene : creature.brain.genome())
            hash.add(gene);
        for (const float gene : creature.learned.genome())
            hash.add(gene);
        for (const float unit : creature.mind.units)
            hash.add(unit);
    }
    return hash.value();
}

std::string stored(const evo::World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules = {}) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}
} // namespace

TEST_CASE("a brain's kind has a name, and a mind has the genes its layout says") {
    CHECK(evo::brain_kind_name(BrainKind::reflex) == "reflex");
    CHECK(evo::brain_kind_name(BrainKind::mind) == "mind");
    CHECK(evo::brain_kind_named("mind") == BrainKind::mind);
    CHECK(evo::brain_kind_named("reflex") == BrainKind::reflex);
    CHECK_FALSE(evo::brain_kind_named("brain"));
    // 12 x (32 + 1) sense weights and biases, 3 x 13 output weights, 12 x 4 temperament
    // weights, 12 x 12 recurrent weights and 12 time constants.
    CHECK(evo::gene_count_of(BrainKind::reflex) == 435);
    CHECK(evo::gene_count_of(BrainKind::mind) == 639);
    CHECK(evo::Brain{}.kind() == BrainKind::reflex);
    CHECK_THROWS_AS(evo::Brain(BrainKind::mind, std::vector<float>(evo::gene_count)), std::invalid_argument);
    CHECK_THROWS_AS(grown_mind(1).as(BrainKind::reflex), std::invalid_argument);
}

TEST_CASE("a reflex brain converts to a mind that decides exactly as it does") {
    std::mt19937 random(7);
    for (int brain = 0; brain < 8; ++brain) {
        const auto reflex = evo::Brain::random(random, 1.5f);
        const auto mind = reflex.as(BrainKind::mind);
        CHECK(mind.kind() == BrainKind::mind);
        CHECK(mind.as(BrainKind::mind).genome() == mind.genome());
        for (std::size_t gene = 0; gene < evo::gene_count; ++gene)
            CHECK(mind.genome()[gene] == reflex.genome()[gene]);
        for (std::size_t unit = 0; unit < evo::hidden_count; ++unit)
            CHECK(mind.time_constant(unit) == 1);
        // Senses after senses, its state carried along: every action the same, bit for bit.
        evo::MindState state;
        int same = 0;
        for (int decision = 0; decision < 500; ++decision) {
            const auto senses = random_senses(random);
            const auto want = reflex.decide(senses);
            const auto got = mind.decide(senses, state, {});
            same += want.forward == got.forward && want.left == got.left && want.call == got.call &&
                    std::bit_cast<std::uint32_t>(want.forward) == std::bit_cast<std::uint32_t>(got.forward) &&
                    std::bit_cast<std::uint32_t>(want.left) == std::bit_cast<std::uint32_t>(got.left);
        }
        CHECK(same == 500);
    }
}

TEST_CASE("teaching a converted mind is teaching its reflex brain") {
    // The school teaches a mind at a = 1 with its recurrent weights zero, which is exactly
    // what it teaches the reflex brain it came from: the school needs no mind of its own.
    std::mt19937 random(9);
    auto reflex = evo::Brain::random(random, 0.6f);
    auto mind = reflex.as(BrainKind::mind);
    evo::MindState rest;
    for (int lesson = 0; lesson < 300; ++lesson) {
        const auto senses = random_senses(random);
        const evo::Action wanted{kinetra::uniform_signed_unit(random), kinetra::uniform_signed_unit(random),
                                 0};
        const float taught = reflex.learn(senses, wanted, 0.05f);
        CHECK(mind.learn(senses, wanted, 0.05f, rest, {}) == taught);
    }
    CHECK(mind.genome() == reflex.as(BrainKind::mind).genome());
}

TEST_CASE("a mind's unit leaks toward its input by its time constant") {
    // One unit feels the attractor ahead through a weight of 1: y steps as
    // (1 - a) * y + a * input with a = 1 / 64, its gene 1.
    auto genes = evo::Brain{}.as(BrainKind::mind).genome();
    genes[evo::senses::attractor_forward] = 1;
    genes[evo::mind::times] = 1;
    genes[evo::mind::times + 1] = 0.5f;
    genes[evo::mind::times + 2] = -0.5f;
    genes[evo::mind::times + 3] = 200;
    genes[evo::mind::times + 4] = -1;
    const evo::Brain mind(BrainKind::mind, genes);
    // 1 + 63 * min(g * g, 1): 1 at a gene of zero, as converted; 64 from |g| = 1 on, and the
    // same for -g as for g.
    CHECK(mind.time_constant(0) == 64);
    CHECK(mind.time_constant(1) == 16.75f);
    CHECK(mind.time_constant(2) == 16.75f);
    CHECK(mind.time_constant(3) == 64);
    CHECK(mind.time_constant(4) == 64);
    CHECK(mind.time_constant(5) == 1);
    // A step of the brain's mutation strength from zero already makes a unit about twice as slow.
    genes[evo::mind::times + 5] = 0.12f;
    CHECK(evo::Brain(BrainKind::mind, genes).time_constant(5) > 1.9f);
    evo::Senses senses{};
    senses[evo::senses::attractor_forward] = 1;
    evo::MindState state;
    mind.decide(senses, state, {});
    CHECK(state.units[0] == 1.f / 64);
    mind.decide(senses, state, {});
    CHECK(state.units[0] == 127.f / 4096);
    // What is gone fades: the input is zero, the unit keeps 63 parts in 64.
    senses[evo::senses::attractor_forward] = 0;
    mind.decide(senses, state, {});
    CHECK(state.units[0] == 127.f / 4096 * (63.f / 64));
    const auto thought = mind.think(senses, state, {});
    CHECK(thought.drive[0] == 0);
    CHECK(thought.hidden[0] > 0);
}

TEST_CASE("a mind feels its temperament and its own units") {
    auto genes = evo::Brain{}.as(BrainKind::mind).genome();
    // Unit 0 feels boldness, unit 1 feels unit 0's state of the decision before.
    genes[evo::mind::temperament + 0] = 2;
    genes[evo::mind::recurrent + 1 * evo::hidden_count + 0] = 1;
    const evo::Brain mind(BrainKind::mind, genes);
    evo::Temperament bold;
    bold.boldness = 1.5f;
    const auto mood = evo::mood_of(bold, 0.675f);
    CHECK(mood[0] == 0.5f);
    CHECK(mood[1] == 0);
    CHECK(evo::mood_of({.diligence = 0.675f}, 0.675f) == evo::Mood{});
    evo::MindState state;
    mind.decide({}, state, mood);
    CHECK(state.units[0] == 1);
    CHECK(state.units[1] == 0);
    mind.decide({}, state, mood);
    // squash(1) = 0.5
    CHECK(state.units[1] == 0.5f);
}

TEST_CASE("a mind learns in its life from the state it holds, and leaves time and recurrence to evolution") {
    const auto mind = grown_mind(3);
    auto learning = mind;
    std::mt19937 random(4);
    const auto senses = random_senses(random);
    evo::MindState held;
    for (auto &unit : held.units)
        unit = kinetra::uniform_signed_unit(random);
    const evo::Mood mood{0.2f, -0.1f, 0.3f, 0.05f};
    const evo::Action wanted{0.8f, -0.5f, 0};
    const float before = learning.learn(senses, wanted, 0.05f, held, mood);
    CHECK(learning.learn(senses, wanted, 0, held, mood) < before);
    for (std::size_t gene = evo::mind::recurrent; gene < evo::mind::count; ++gene)
        CHECK(learning.genome()[gene] == mind.genome()[gene]);
    bool moods_changed = false;
    for (std::size_t gene = evo::mind::temperament; gene < evo::mind::recurrent; ++gene)
        moods_changed = moods_changed || learning.genome()[gene] != mind.genome()[gene];
    CHECK(moods_changed);
}

TEST_CASE("a mind mutates with one draw per gene in its order") {
    const auto mind = grown_mind(5);
    std::mt19937 drawn(11), counted(11);
    CHECK(mind.mutated(drawn, 0, 1).genome() == mind.genome());
    for (std::size_t gene = 0; gene < evo::mind::count; ++gene)
        static_cast<void>(kinetra::uniform_unit(counted));
    CHECK(drawn == counted);
}

TEST_CASE("food out of sight: a mind with a slow unit keeps heading there longer than a reflex brain") {
    // A chaser (test_worlds.h) turns toward food on its left while it smells it. Then the
    // food passes out of sight: its senses fall to zero.
    const auto reflex = evo::testing::chaser();
    auto genes = reflex.as(BrainKind::mind).genome();
    // The mind's unit for the left keeps what it sensed for about ten decisions.
    genes[evo::mind::times + 1] = 0.375f;
    const evo::Brain mind(BrainKind::mind, genes);
    evo::Senses smelling{};
    smelling[evo::senses::attractor_left] = 1;
    smelling[evo::senses::attractor_near] = 0.5f;
    const evo::Senses lost{};
    evo::MindState state;
    for (int decision = 0; decision < 20; ++decision)
        mind.decide(smelling, state, {});
    CHECK(mind.decide(smelling, state, {}).left > 0.5f);
    CHECK(reflex.decide(smelling).left > 0.5f);
    int reflex_turning = 0, mind_turning = 0;
    for (int decision = 0; decision < 30; ++decision) {
        reflex_turning += reflex.decide(lost).left > 0.1f;
        mind_turning += mind.decide(lost, state, {}).left > 0.1f;
    }
    CHECK(reflex_turning == 0);
    // A second and more at a decision every tenth of a second.
    CHECK(mind_turning >= 10);
}

TEST_CASE("a world of converted minds without births lives exactly as the reflex world") {
    // Imitation and experience on, so that learning in a life with a mind's state is covered.
    auto settings = evo::testing::bare(24, 0);
    settings.half_extents = {32, 20};
    settings.food_at_start = 120;
    settings.food_per_second = 4;
    settings.breed_energy = settings.energy_limit = 1e9f;
    settings.imitation_rate = 0.03f;
    settings.experience_rate = evo::experience_learning_rate;
    const auto founders = wanderers(2);
    evo::World reflexes(settings, 42, founders);
    settings.brain_kind = BrainKind::mind;
    evo::World minds(settings, 42, founders);
    CHECK(minds.creatures().front().brain.kind() == BrainKind::mind);
    run(reflexes, 900);
    run(minds, 900);
    CHECK(reflexes.tally().births == 0);
    CHECK(reflexes.tally().eaten > 0);
    CHECK(lived(minds) == lived(reflexes));
    for (std::size_t index = 0; index < reflexes.creatures().size(); ++index)
        CHECK(minds.creatures()[index].learned.genome() ==
              reflexes.creatures()[index].learned.as(BrainKind::mind).genome());
}

TEST_CASE("a seeded world of minds is the recorded one on every platform") {
    evo::WorldSettings settings;
    settings.brain_kind = BrainKind::mind;
    evo::World world(settings, 42, wanderers(2));
    run(world, 900);
    CHECK(world.tally().births > 0);
    // The reflex world of world_tests.cpp holds 104 here: a child's mind draws more genes,
    // and its units grow slower.
    CHECK(world.creatures().size() == 98);
    CHECK(mind_fingerprint(world) == 6903594224151422938u);
}

TEST_CASE("a mind is refused in a world of reflex brains, and a duel of kinds is one of minds") {
    const std::vector<evo::Founder> founders{{grown_mind(1), 0}};
    CHECK_THROWS_WITH_AS(evo::World({}, 1, founders), doctest::Contains("--brain-kind mind"),
                         std::invalid_argument);
    const auto duel = evo::duel_between({evo::Decoded{grown_mind(1)}, evo::Decoded{evo::testing::chaser()}});
    CHECK(duel.settings.brain_kind == BrainKind::mind);
    CHECK(evo::duel_between({evo::Decoded{evo::testing::chaser()}, evo::Decoded{evo::testing::chaser()}})
              .settings.brain_kind == BrainKind::reflex);
}

TEST_CASE("a world of minds stored mid-life goes on tick for tick") {
    auto settings = evo::with_patches({});
    settings.brain_kind = BrainKind::mind;
    settings.imitation_rate = 0.03f;
    const std::vector<evo::Founder> founders{{grown_mind(6), 0}, {grown_mind(7), 1}};
    evo::World world(settings, 8, founders);
    run(world, 600);
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 6\nbrain mind 32 12 3 0\n"));
    // A world keeps its shape; the rules it lives under, such as imitation, are the caller's.
    auto again = restored(text, settings);
    CHECK(again.settings().brain_kind == BrainKind::mind);
    CHECK(stored(again) == text);
    CHECK(mind_fingerprint(again) == mind_fingerprint(world));
    run(world, 600);
    run(again, 600);
    CHECK(mind_fingerprint(again) == mind_fingerprint(world));
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a stored mind's state that is shorter than today's is read at rest for the rest") {
    auto settings = evo::testing::bare(2, 0);
    settings.brain_kind = BrainKind::mind;
    evo::World world(settings, 3, std::vector<evo::Founder>{{grown_mind(2), 0}});
    run(world, 60);
    const auto held = world.creatures().front().mind;
    CHECK(held.units[0] != 0);
    auto text = stored(world);
    // The first creature's line ends with its mind: keep only its first unit.
    const auto line = text.find("\nc ");
    const auto end = text.find('\n', line + 1);
    const auto word = text.rfind(' ', end);
    text.erase(word + 1 + 8, end - (word + 1 + 8));
    const auto again = restored(text);
    CHECK(again.creatures().front().mind.units[0] == held.units[0]);
    for (std::size_t unit = 1; unit < evo::hidden_count; ++unit)
        CHECK(again.creatures().front().mind.units[unit] == 0);
    // A state longer than today's is no mind's.
    auto longer = stored(world);
    longer.insert(longer.find('\n', longer.find("\nc ") + 1), "00000000");
    CHECK_THROWS_WITH_AS(restored(longer), doctest::Contains("is not the state of a mind"),
                         std::runtime_error);
}

TEST_CASE("a stored world of reflex brains lives on as minds when the rules ask for them") {
    auto settings = evo::testing::bare(6, 0);
    settings.food_at_start = 40;
    settings.breed_energy = settings.energy_limit = 1e9f;
    evo::World world(settings, 5, wanderers(5));
    run(world, 120);
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 2\nsenses 32 12 3\n"));
    auto rules = settings;
    rules.brain_kind = BrainKind::mind;
    auto minds = restored(text, rules);
    CHECK(minds.settings().brain_kind == BrainKind::mind);
    for (std::size_t index = 0; index < world.creatures().size(); ++index)
        CHECK(minds.creatures()[index].brain.genome() ==
              world.creatures()[index].brain.as(BrainKind::mind).genome());
    CHECK(minds.founders().front().brain.kind() == BrainKind::mind);
    run(world, 300);
    run(minds, 300);
    CHECK(lived(minds) == lived(world));
    // Without the rule it stays as it was.
    CHECK(stored(restored(text, settings)) == text);
}

TEST_CASE("a generation of minds is stored as version 5 and read back exactly") {
    auto settings = evo::testing::bare(4, 0);
    settings.brain_kind = BrainKind::mind;
    evo::World world(settings, 9, std::vector<evo::Founder>{{grown_mind(8), 0}});
    std::ostringstream out;
    evo::write(out, evo::snapshot(world, 9));
    CHECK(out.str().starts_with("evo-snapshot 5\nbrain mind 32 12 3 0\n"));
    std::istringstream in(out.str());
    const auto read = evo::read(in);
    REQUIRE(read.creatures.size() == world.creatures().size());
    for (std::size_t index = 0; index < read.creatures.size(); ++index) {
        CHECK(read.creatures[index].brain.kind() == BrainKind::mind);
        CHECK(read.creatures[index].brain.genome() == world.creatures()[index].brain.genome());
    }
    std::ostringstream again;
    evo::write(again, read);
    CHECK(again.str() == out.str());
}

TEST_CASE("a mind's code is EVO3- and decodes to nearly the same mind") {
    const auto mind = grown_mind(10);
    const auto code = evo::encode(mind, evo::Role::hunter);
    CHECK(code.starts_with("EVO3-"));
    CHECK(code.size() < 900);
    const auto decoded = evo::decode(code);
    CHECK(decoded.brain.kind() == BrainKind::mind);
    CHECK(decoded.role == evo::Role::hunter);
    CHECK(evo::encode(decoded.brain, evo::Role::hunter) == code);
    // Each group within half a step of its own scale: a time constant keeps its precision
    // although the weights are smaller.
    const auto &genes = mind.genome();
    for (std::size_t gene = evo::mind::times; gene < evo::mind::count; ++gene)
        CHECK(std::abs(decoded.brain.genome()[gene] - genes[gene]) <= 0.4f / 127 * 0.5001f);
    for (std::size_t gene = evo::mind::recurrent; gene < evo::mind::times; ++gene)
        CHECK(std::abs(decoded.brain.genome()[gene] - genes[gene]) <= 0.4f / 127 * 0.5001f);
    // With its genes beside the brain.
    evo::Body body;
    body.size = 1.5f;
    const auto with_body = evo::encode(mind, evo::Role::grazer, body);
    CHECK(with_body.starts_with("EVO3-"));
    CHECK(evo::decode(with_body).body == body);
    // A changed character is caught.
    auto changed = code;
    changed[40] = changed[40] == 'A' ? 'B' : 'A';
    CHECK_THROWS_WITH_AS(evo::decode(changed), doctest::Contains("Invalid creature code"),
                         std::invalid_argument);
    // A reflex brain keeps its code.
    CHECK(evo::encode(evo::testing::chaser(), evo::Role::grazer).starts_with("EVO1-"));
}
