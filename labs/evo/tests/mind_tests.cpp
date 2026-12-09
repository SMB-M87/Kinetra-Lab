// The mind (#651, steps 1 to 3): a brain of continuous-time recurrent units with attention
// to the objects near and reward learning in its life, its exact conversion from a reflex
// brain, and the formats that keep it.
#include "evo/archive.h"
#include "evo/brain.h"
#include "evo/code.h"
#include "evo/genes.h"
#include "evo/lessons.h"
#include "evo/senses.h"
#include "evo/trials.h"
#include "evo/world.h"

#include "kinetra_lab/testing/test_support.h"
#include "test_worlds.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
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

/// A mind that has evolved: random weights, recurrent weights, time constants from 1 to 11
/// (genes from 0 to 0.4) and attention weights.
evo::Brain grown_mind(std::uint32_t seed) {
    std::mt19937 random(seed);
    auto genes = evo::Brain::random(random, 0.6f).as(BrainKind::mind).genome();
    for (std::size_t gene = evo::mind::temperament; gene < evo::mind::times; ++gene)
        genes[gene] = kinetra::uniform_signed_unit(random) * 0.4f;
    for (std::size_t gene = evo::mind::times; gene < evo::mind::first_count; ++gene)
        genes[gene] = 0.4f * kinetra::uniform_unit(random);
    for (std::size_t gene = evo::mind::attended; gene < evo::mind::count; ++gene)
        genes[gene] = kinetra::uniform_signed_unit(random) * 0.5f;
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

/// lived(), the genes of every brain, every mind's state and the objects it saw.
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
        for (const auto &object : creature.seen)
            for (const float number : object)
                hash.add(number);
    }
    return hash.value();
}

/// mind_fingerprint() and what reward made of every mind: critic, traces, reward and surprise.
std::uint64_t rewarded_fingerprint(const evo::World &world) {
    kinetra_lab::testing::Fingerprint hash;
    hash.add(mind_fingerprint(world));
    for (const auto &creature : world.creatures()) {
        for (const float number : creature.mind.critic)
            hash.add(number);
        for (const float number : creature.mind.traces)
            hash.add(number);
        hash.add(creature.mind.reward);
        hash.add(creature.mind.surprise);
    }
    return hash.value();
}

/// Where a brain's output weights start in its genome, and how many there are.
constexpr std::size_t output_start = (evo::senses::count + 1) * evo::hidden_count,
                      output_end = output_start + evo::reward::trace_count;

/// Objects with `filled` slots of random numbers and kinds, the rest empty.
evo::Objects random_objects(std::mt19937 &random, std::size_t filled) {
    evo::Objects objects{};
    for (std::size_t slot = 0; slot < filled; ++slot) {
        for (std::size_t number = 0; number < evo::objects::food; ++number)
            objects[slot][number] = kinetra::uniform_signed_unit(random);
        objects[slot][evo::objects::food + static_cast<std::size_t>(kinetra::uniform_index(random, 5))] = 1;
    }
    return objects;
}

/// The slot with the most attention.
std::size_t most_attended(const evo::Brain::Thought &thought) {
    return static_cast<std::size_t>(std::ranges::max_element(thought.attention) - thought.attention.begin());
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
    // weights, 12 x 12 recurrent weights and 12 time constants; attention: 12 x 9 weights on
    // the attended value, a query of 4 x (32 + 1) and keys of 4 x (9 + 1).
    CHECK(evo::gene_count_of(BrainKind::reflex) == 435);
    CHECK(evo::mind::first_count == 639);
    CHECK(evo::gene_count_of(BrainKind::mind) == 919);
    CHECK(evo::mind_genes(0) == 639u);
    CHECK(evo::mind_genes(4) == 919u);
    CHECK_FALSE(evo::mind_genes(3));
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
            // Objects near or none: a converted mind's attention weighs them, and adds nothing.
            const auto objects = random_objects(random, static_cast<std::size_t>(decision % 5));
            const auto got = mind.decide(senses, state, {}, objects);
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
    // Time constants, recurrent weights and attention are not learned in a life.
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
    // and its units grow slower, and with attention (#651 step 2) it decides with nine more
    // inputs.
    CHECK(world.creatures().size() == 108);
    CHECK(mind_fingerprint(world) == 9400566369253318565u);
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
    CHECK(text.starts_with("evo-world 6\nbrain mind 32 12 3 4\n"));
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
    // A state longer than today's is no mind's: today's holds 102 numbers (12 units, 36 for the
    // objects seen, 13 for the critic, 39 traces, the reward and the surprise), this one 103.
    auto longer = stored(world);
    longer.insert(longer.find('\n', longer.find("\nc ") + 1),
                  std::string(std::size_t{8} * (102 - 48 + 1), '0'));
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
    CHECK(out.str().starts_with("evo-snapshot 5\nbrain mind 32 12 3 4\n"));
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
    CHECK(code.size() < 1300);
    const auto decoded = evo::decode(code);
    CHECK(decoded.brain.kind() == BrainKind::mind);
    CHECK(decoded.role == evo::Role::hunter);
    CHECK(evo::encode(decoded.brain, evo::Role::hunter) == code);
    // Each group within half a step of its own scale: a time constant keeps its precision
    // although the weights are smaller.
    const auto &genes = mind.genome();
    for (std::size_t gene = evo::mind::times; gene < evo::mind::first_count; ++gene)
        CHECK(std::abs(decoded.brain.genome()[gene] - genes[gene]) <= 0.4f / 127 * 0.5001f);
    for (std::size_t gene = evo::mind::attended; gene < evo::mind::count; ++gene)
        CHECK(std::abs(decoded.brain.genome()[gene] - genes[gene]) <= 0.5f / 127 * 0.5001f);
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

TEST_CASE("sense fills the nearest objects in the sensor's frame, nearest first") {
    evo::Sensor sensor;
    sensor.radius = 0.5f;
    sensor.max_speed = 2;
    sensor.velocity = {1, 0};
    sensor.attractor = kinetra::Vec2{3, 0};
    // Reach: 12 radii, 6 units. A kin to the left, a stranger beyond reach, a hunter behind
    // that comes closer, a stranger right of it.
    const std::vector<evo::Neighbor> neighbors{
        {{0, 2}, 0.5f, false, 0, std::nullopt, {}, true},
        {{0, 20}, 0.5f, false, 0, std::nullopt, {}, false},
        {{-2.5f, 0}, 0.5f, true, 0, std::nullopt, {3, 0}, false},
        {{0, -4}, 0.5f, false, 0, std::nullopt, {}, false},
    };
    const std::vector<kinetra::Vec2> fires{{4.5f, 0}};
    evo::Objects objects;
    const auto felt = evo::sense(sensor, neighbors, {}, {}, nullptr, &objects, fires);
    // The senses are as without objects.
    CHECK(felt == evo::sense(sensor, neighbors, {}));
    // Gaps: the kin 1, the hunter 1.5, the stranger 3, the food 3, the fire 4.5: the fire is
    // the fifth and left out; of the stranger and the food, the food came first.
    CHECK(objects[0][evo::objects::kin] == 1);
    CHECK(objects[0][evo::objects::left] == 1);
    CHECK(objects[0][evo::objects::forward] == 0);
    CHECK(objects[0][evo::objects::near] == doctest::Approx(1 - 1.f / 6));
    CHECK(objects[1][evo::objects::hunter] == 1);
    CHECK(objects[1][evo::objects::forward] == -1);
    // It runs at 3 toward the sensor, which runs away at 1: the gap closes at 2, one top speed.
    CHECK(objects[1][evo::objects::closing] == 1);
    CHECK(objects[2][evo::objects::food] == 1);
    CHECK(objects[2][evo::objects::forward] == 1);
    // Running toward it at half its top speed.
    CHECK(objects[2][evo::objects::closing] == 0.5f);
    CHECK(objects[3][evo::objects::stranger] == 1);
    CHECK(objects[3][evo::objects::left] == -1);
    for (const auto &object : objects)
        CHECK(evo::filled(object));
    // Fewer objects than slots: the rest are empty; the fire alone is one.
    evo::Sensor alone;
    const auto by_fire = std::vector<kinetra::Vec2>{{1, 1}};
    evo::sense(alone, {}, {}, {}, nullptr, &objects, by_fire);
    CHECK(objects[0][evo::objects::fire] == 1);
    for (std::size_t slot = 1; slot < evo::objects::slots; ++slot)
        CHECK(objects[slot] == evo::Object{});
    CHECK_FALSE(evo::filled(objects[1]));
}

TEST_CASE("a creature and a teacher in the same scene attend to the same objects") {
    // A teacher passes sense() its scene's bodies (evo/school); a world its creatures. Both
    // must give the same slots, and a decision through the index of places the same as
    // senses_of() among all creatures.
    auto settings = evo::testing::bare(16, 3);
    settings.food_at_start = 30;
    // Every tick decides, so that each is taken just before a decision.
    settings.decision_ticks = 1;
    settings.brain_kind = BrainKind::mind;
    const std::vector<evo::Founder> founders{{evo::testing::chaser(), 0},
                                             {evo::testing::chaser(), 1},
                                             {evo::testing::chaser(), 2, evo::Role::hunter}};
    evo::World world(settings, 4, founders);
    std::size_t compared = 0, kin = 0, strangers = 0, hunters = 0, food = 0;
    for (int decision = 0; decision < 8; ++decision) {
        // By ID: the tick's births and deaths reorder the creatures.
        std::map<std::uint32_t, evo::Objects> expected;
        for (const auto &creature : world.creatures()) {
            evo::Objects objects;
            world.senses_of(creature, nullptr, &objects);
            // The same scene as a teacher describes it.
            evo::Sensor sensor;
            sensor.position = creature.position;
            sensor.velocity = creature.velocity;
            sensor.facing = creature.facing;
            sensor.radius = world.settings().creature_radius * creature.body.size;
            sensor.max_speed = world.settings().max_speed;
            sensor.attractor = world.attractor_of(creature);
            std::vector<evo::Neighbor> scene;
            for (const auto &other : world.creatures())
                if (&other != &creature)
                    scene.push_back({other.position, world.settings().creature_radius * other.body.size,
                                     other.role == evo::Role::hunter, other.action.call, other.id,
                                     other.velocity, other.tribe == creature.tribe});
            evo::Objects taught;
            evo::sense(sensor, scene, {}, world.settings().sense, nullptr, &taught);
            CHECK(taught == objects);
            for (const auto &object : objects) {
                kin += object[evo::objects::kin] > 0;
                strangers += object[evo::objects::stranger] > 0;
                hunters += object[evo::objects::hunter] > 0;
                food += object[evo::objects::food] > 0;
            }
            expected[creature.id] = objects;
        }
        world.tick();
        for (const auto &creature : world.creatures()) {
            const auto found = expected.find(creature.id);
            if (found == expected.end())
                continue;
            CHECK(creature.seen == found->second);
            ++compared;
        }
    }
    CHECK(compared > 50);
    CHECK(kin > 0);
    CHECK(strangers > 0);
    CHECK(hunters > 0);
    CHECK(food > 0);
}

TEST_CASE(
    "attention weights are positive and sum to one, an empty slot weighs zero, and nothing near is zero") {
    const auto mind = grown_mind(12);
    std::mt19937 random(13);
    for (int trial = 0; trial < 200; ++trial) {
        const auto filled = static_cast<std::size_t>(trial % 5);
        const auto objects = random_objects(random, filled);
        const auto thought = mind.think(random_senses(random), {}, {}, objects);
        float sum = 0;
        for (std::size_t slot = 0; slot < evo::objects::slots; ++slot) {
            if (slot < filled)
                CHECK(thought.attention[slot] > 0);
            else
                CHECK(thought.attention[slot] == 0);
            sum += thought.attention[slot];
        }
        if (filled == 0) {
            // No division 0 / 0: the attended value is zero, and so are the weights.
            CHECK(sum == 0);
            CHECK(thought.attended == evo::Object{});
            CHECK(std::isfinite(thought.action.forward));
            CHECK(std::isfinite(thought.action.left));
        } else {
            CHECK(sum == doctest::Approx(1).epsilon(1e-6));
            // The attended value is the weighted sum of the objects.
            for (std::size_t number = 0; number < evo::objects::count; ++number) {
                float value = 0;
                for (std::size_t slot = 0; slot < filled; ++slot)
                    value += thought.attention[slot] * objects[slot][number];
                CHECK(thought.attended[number] == doctest::Approx(value).epsilon(1e-6));
            }
        }
    }
    // A converted mind attends to every object alike.
    const auto converted = evo::testing::chaser().as(BrainKind::mind);
    const auto even = converted.think({}, {}, {}, random_objects(random, 4));
    for (const float weight : even.attention)
        CHECK(weight == 0.25f);
}

TEST_CASE("a school teaches a mind's attention along its gradient, and a life does not") {
    std::mt19937 random(14);
    const auto mind = evo::Brain::random(random, 0.3f, BrainKind::mind);
    // A school's pupil starts with its query and keys drawn: from zero they would not move.
    CHECK(mind.genome()[evo::mind::query] != 0);
    CHECK(mind.genome()[evo::mind::keys] != 0);
    for (std::size_t gene = evo::mind::temperament; gene < evo::mind::times; ++gene)
        CHECK(mind.genome()[gene] == 0);
    const auto senses = random_senses(random);
    const auto objects = random_objects(random, 3);
    const evo::Action wanted{0.7f, -0.6f, 0};
    const float rate = 0.01f;
    auto taught = mind;
    taught.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school);
    auto lived_through = mind;
    lived_through.learn(senses, wanted, rate, {}, {}, objects);
    for (std::size_t gene = evo::mind::attended; gene < evo::mind::count; ++gene)
        CHECK(lived_through.genome()[gene] == mind.genome()[gene]);
    // Each attention gene moved by rate / 2 times the slope of the squared error, as a
    // difference of errors measures it.
    const auto error_with = [&](std::size_t gene, float value) {
        auto genes = mind.genome();
        genes[gene] = value;
        evo::Brain changed(BrainKind::mind, genes);
        return static_cast<double>(changed.learn(senses, wanted, 0, {}, {}, objects));
    };
    int checked = 0;
    // Genes on an object's direction, nearness and closing, which every object has.
    for (const std::size_t gene : {evo::mind::attended + 3, evo::mind::attended + 38, evo::mind::query + 2,
                                   evo::mind::query + evo::senses::count, evo::mind::keys + 2,
                                   evo::mind::keys + 2 * (evo::objects::count + 1) + evo::objects::count}) {
        const float at = mind.genome()[gene], step = 1e-2f;
        const double slope = (error_with(gene, at + step) - error_with(gene, at - step)) / (2.0 * step);
        const double moved = static_cast<double>(taught.genome()[gene]) - at;
        CHECK(moved != 0);
        CHECK(moved == doctest::Approx(-rate / 2 * slope).epsilon(0.05).scale(1e-6));
        ++checked;
    }
    CHECK(checked == 6);
    // Taught over a school's lessons, the error falls.
    evo::Lessons lessons;
    for (int lesson = 0; lesson < 64; ++lesson) {
        const auto seen = random_objects(random, static_cast<std::size_t>(1 + lesson % 4));
        // The wanted turn is the left of the hunter, wherever it lies among the objects.
        float left = 0;
        for (const auto &object : seen)
            if (object[evo::objects::hunter] > 0)
                left = object[evo::objects::left];
        lessons.push_back({random_senses(random), {0, left, 0}, seen});
    }
    auto pupil = mind;
    std::mt19937 drawing(15);
    const auto report =
        evo::teach(pupil, lessons, {.steps = 20000, .rate = 0.05f, .initial_scale = 0.3f}, drawing);
    CHECK(report.after < report.before * 0.8f);
}

TEST_CASE("a school's second target moves only a mind's query and keys, along its gradient (#633)") {
    std::mt19937 random(16);
    const auto mind = evo::Brain::random(random, 0.3f, BrainKind::mind);
    const auto senses = random_senses(random);
    const auto objects = random_objects(random, 3);
    const evo::Action wanted{0.4f, 0.5f, 0};
    const float rate = 0.01f;
    const evo::Brain::AttentionTarget attend{1, 0.5f};
    auto plain = mind;
    plain.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school);
    auto targeted = mind;
    targeted.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school, &attend);
    // Every gene but the query's and the keys' moves as without the target, bit for bit.
    for (std::size_t gene = 0; gene < evo::mind::query; ++gene)
        CHECK(targeted.genome()[gene] == plain.genome()[gene]);
    // A weight of zero is no target at all; a life, a reflex brain and an empty slot take none.
    auto weightless = mind;
    const evo::Brain::AttentionTarget none{1, 0};
    weightless.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school, &none);
    CHECK(weightless.genome() == plain.genome());
    auto lived = mind, lived_targeted = mind;
    lived.learn(senses, wanted, rate, {}, {}, objects);
    lived_targeted.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::life, &attend);
    CHECK(lived_targeted.genome() == lived.genome());
    auto reflex = evo::testing::chaser(), reflex_targeted = evo::testing::chaser();
    reflex.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school);
    reflex_targeted.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school, &attend);
    CHECK(reflex_targeted.genome() == reflex.genome());
    auto empty = mind;
    const evo::Brain::AttentionTarget beyond{3, 0.5f};
    empty.learn(senses, wanted, rate, {}, {}, objects, evo::Brain::Teaching::school, &beyond);
    CHECK(empty.genome() == plain.genome());

    // The query and the keys move by rate / 2 times the slope of the action's squared error
    // plus the weight times that of the attended value's distance to the target object.
    const auto error_with = [&](std::size_t gene, float value) {
        auto genes = mind.genome();
        genes[gene] = value;
        evo::Brain changed(BrainKind::mind, genes);
        const auto attended = changed.think(senses, {}, {}, objects).attended;
        double distance = 0;
        for (std::size_t number = 0; number < evo::objects::count; ++number) {
            const double gap = attended[number] - objects[attend.slot][number];
            distance += gap * gap;
        }
        return static_cast<double>(changed.learn(senses, wanted, 0, {}, {}, objects)) +
               static_cast<double>(attend.weight) * distance;
    };
    for (const std::size_t gene :
         {evo::mind::query + 2, evo::mind::query + evo::senses::count, evo::mind::keys + 2,
          evo::mind::keys + 2 * (evo::objects::count + 1) + evo::objects::count}) {
        const float at = mind.genome()[gene], step = 1e-2f;
        const double slope = (error_with(gene, at + step) - error_with(gene, at - step)) / (2.0 * step);
        const double moved = static_cast<double>(targeted.genome()[gene]) - at;
        CHECK(moved != static_cast<double>(plain.genome()[gene]) - at);
        CHECK(moved == doctest::Approx(-rate / 2 * slope).epsilon(0.05).scale(1e-6));
    }

    // Taught over lessons whose target is the hunter, a pupil attends to the hunter more.
    evo::Lessons lessons;
    for (int lesson = 0; lesson < 64; ++lesson) {
        const auto seen = random_objects(random, static_cast<std::size_t>(1 + lesson % 4));
        std::optional<std::size_t> hunter;
        for (std::size_t slot = 0; slot < evo::objects::slots; ++slot)
            if (seen[slot][evo::objects::hunter] > 0)
                hunter = slot;
        lessons.push_back({random_senses(random), {}, seen, hunter});
    }
    const auto on_target = [&](const evo::Brain &brain) {
        double weight = 0;
        for (const auto &lesson : lessons)
            if (lesson.encounter)
                weight += brain.think(lesson.senses, {}, {}, lesson.objects).attention[*lesson.encounter];
        return weight;
    };
    auto without = mind, with = mind;
    std::mt19937 drawing(17), again(17);
    evo::teach(without, lessons, {.steps = 20000, .rate = 0.05f}, drawing);
    evo::teach(with, lessons, {.steps = 20000, .rate = 0.05f, .attention_weight = 0.5f}, again);
    CHECK(on_target(with) > on_target(without) * 1.2);
    // Without a weight, lessons with a target teach as lessons without one, bit for bit.
    auto bare = lessons;
    for (auto &lesson : bare)
        lesson.encounter.reset();
    auto from_bare = mind;
    std::mt19937 bare_drawing(17);
    evo::teach(from_bare, bare, {.steps = 20000, .rate = 0.05f}, bare_drawing);
    CHECK(from_bare.genome() == without.genome());
    CHECK_THROWS_AS(evo::teach(from_bare, lessons, {.attention_weight = -1}, drawing), std::invalid_argument);
}

TEST_CASE("a mind whose query favours hunters turns its attention from its food to a hunter behind it") {
    // A creature runs toward food ahead; a hunter comes up behind it, faster. Its mind's query
    // and keys meet on the hunter flag, so while the hunter is out of sense range its food has
    // all its attention, and once the hunter is near, the hunter has the most.
    auto genes = evo::testing::chaser().as(BrainKind::mind).genome();
    genes[evo::mind::query + evo::senses::count] = 3;
    genes[evo::mind::keys + evo::objects::hunter] = 3;
    // The attended direction turns the creature: it runs from what it attends to.
    genes[evo::mind::attended + 1 * evo::objects::count + evo::objects::left] = -4;
    const evo::Brain mind(BrainKind::mind, genes);
    evo::Sensor sensor;
    sensor.radius = 0.5f;
    sensor.max_speed = 2;
    sensor.velocity = {1, 0};
    sensor.attractor = kinetra::Vec2{4, 0};
    evo::MindState state;
    std::vector<std::size_t> most;
    float hunter_weight = 0;
    for (int decision = 0; decision < 12; ++decision) {
        // The hunter starts 12 units behind and gains a unit per decision, a little to the left.
        const kinetra::Vec2 hunter{-12.f + static_cast<float>(decision), 0.5f};
        const std::vector<evo::Neighbor> near{{hunter, 0.5f, true, 0, std::nullopt, {2, 0}, false}};
        evo::Objects objects;
        const auto felt = evo::sense(sensor, near, {}, {}, nullptr, &objects);
        const auto thought = mind.think(felt, state, {}, objects);
        state = thought.state;
        const auto slot = most_attended(thought);
        most.push_back(objects[slot][evo::objects::hunter] > 0 ? 1u : 0u);
        if (objects[slot][evo::objects::hunter] > 0)
            hunter_weight = thought.attention[slot];
    }
    // First the food alone, at the end the hunter, and once it turned, it stayed there.
    CHECK(most.front() == 0);
    CHECK(most.back() == 1);
    CHECK(std::ranges::is_sorted(most));
    // (1 + squash(9))^2 = 3.61 against 1 for the food: about 0.78.
    CHECK(hunter_weight > 0.75f);
}

TEST_CASE("a mind stored before attention reads with its attention zero") {
    // A code, a generation and a world of step 1's minds hold 639 genes and no slots.
    auto first = grown_mind(16).genome();
    first.resize(evo::mind::first_count);
    auto full = first;
    full.resize(evo::mind::count, 0.f);
    const evo::Brain expected(BrainKind::mind, full);
    // A world: its layout says no slots, its minds' genes and states are shorter.
    auto settings = evo::testing::bare(3, 0);
    settings.brain_kind = BrainKind::mind;
    evo::World world(settings, 3, std::vector<evo::Founder>{{expected, 0}});
    run(world, 60);
    auto text = stored(world);
    const auto layout = text.find("brain mind 32 12 3 4");
    REQUIRE(layout != std::string::npos);
    text[layout + std::string_view("brain mind 32 12 3 ").size()] = '0';
    // Every brain's genes are written as one word of 8 characters each: cut the attention.
    const std::size_t full_word = evo::mind::count * 8, first_word = evo::mind::first_count * 8;
    std::size_t brains = 0;
    for (std::size_t at = 0; (at = text.find(' ', at)) != std::string::npos; ++at) {
        const auto end = text.find_first_of(" \n", at + 1);
        if (end - at - 1 == full_word) {
            text.erase(at + 1 + first_word, full_word - first_word);
            ++brains;
        }
    }
    CHECK(brains >= 4);
    // And each creature's state down to its units, as step 1 wrote it.
    std::size_t states = 0;
    for (std::size_t line = text.find("\nc "); line != std::string::npos;
         line = text.find("\nc ", line + 1)) {
        const auto end = text.find('\n', line + 1);
        const auto word = text.rfind(' ', end);
        text.erase(word + 1 + evo::hidden_count * 8, end - (word + 1 + evo::hidden_count * 8));
        ++states;
    }
    CHECK(states == world.creatures().size());
    const auto again = restored(text);
    REQUIRE(again.creatures().size() == world.creatures().size());
    for (std::size_t index = 0; index < again.creatures().size(); ++index) {
        CHECK(again.creatures()[index].brain.genome() == expected.genome());
        CHECK(again.creatures()[index].mind == world.creatures()[index].mind);
        CHECK(again.creatures()[index].seen == evo::Objects{});
    }
    CHECK(stored(again).starts_with("evo-world 6\nbrain mind 32 12 3 4\n"));
    // A generation.
    std::ostringstream out;
    evo::write(out, evo::snapshot(world, 3));
    auto generation = out.str();
    generation.replace(generation.find("brain mind 32 12 3 4"), 20, "brain mind 32 12 3 0");
    for (std::size_t at = 0; (at = generation.find(' ', at)) != std::string::npos; ++at) {
        const auto end = generation.find_first_of(" \n", at + 1);
        if (end - at - 1 == full_word)
            generation.erase(at + 1 + first_word, full_word - first_word);
    }
    std::istringstream in(generation);
    const auto read = evo::read(in);
    REQUIRE_FALSE(read.creatures.empty());
    for (const auto &creature : read.creatures)
        CHECK(creature.brain.genome() == expected.genome());
    // Three slots are no layout this program knows.
    auto three = stored(world);
    three.replace(three.find("brain mind 32 12 3 4"), 20, "brain mind 32 12 3 3");
    CHECK_THROWS_AS(restored(three), std::runtime_error);
}

TEST_CASE("reward moves the critic and the traced output weights by the temporal-difference error") {
    // A converted chaser at rest with a zero critic, rewarded once: delta is the reward itself,
    // the critic's bias takes rate * delta, its weights nothing (the earlier units were at
    // rest), and no output weight moves, since every trace was zero.
    auto mind = evo::testing::chaser().as(BrainKind::mind);
    const auto born = mind.genome();
    evo::Senses smelling{};
    smelling[evo::senses::attractor_left] = 1;
    smelling[evo::senses::attractor_near] = 0.5f;
    evo::MindState state;
    const auto rest = state;
    const auto action = mind.decide(smelling, state, {});
    state.reward = 1;
    constexpr float rate = 0.5f;
    mind.reinforce(rest, state, action, rate);
    CHECK(state.surprise == 1);
    CHECK(state.reward == 0);
    CHECK(state.critic[evo::hidden_count] == rate);
    for (std::size_t unit = 0; unit < evo::hidden_count; ++unit)
        CHECK(state.critic[unit] == 0);
    CHECK(mind.genome() == born);
    // Each trace is its output times its unit's hidden value, or the output for a bias.
    const auto hidden = evo::hidden_values(state);
    CHECK(state.traces[evo::hidden_count] == action.forward);
    CHECK(state.traces[(evo::hidden_count + 1) + 2] == action.left * hidden[2]);
    CHECK(state.traces[2 * (evo::hidden_count + 1) + evo::hidden_count] == action.call);
    // The next decision, unrewarded: delta = 0.9 * V - V_prev, and every output weight moves
    // by rate * delta times its trace, the rest of the genome not at all.
    const auto earlier = state;
    const auto traces = state.traces;
    mind.decide(smelling, state, {});
    float value = earlier.critic[evo::hidden_count], value_before = earlier.critic[evo::hidden_count];
    const auto now = evo::hidden_values(state);
    for (std::size_t unit = 0; unit < evo::hidden_count; ++unit) {
        value += earlier.critic[unit] * now[unit];
        value_before += earlier.critic[unit] * hidden[unit];
    }
    const auto weights = mind.genome();
    mind.reinforce(earlier, state, action, rate);
    const float delta = evo::reward::discount * value - value_before;
    CHECK(state.surprise == delta);
    for (std::size_t gene = 0; gene < mind.genome().size(); ++gene)
        if (gene >= output_start && gene < output_end)
            CHECK(mind.genome()[gene] == weights[gene] + rate * delta * traces[gene - output_start]);
        else
            CHECK(mind.genome()[gene] == weights[gene]);
    // A trace decays by 0.8 and adds what was done.
    CHECK(state.traces[evo::hidden_count] ==
          evo::reward::trace_decay * traces[evo::hidden_count] + action.forward);
    // A reflex brain is left as it is.
    auto reflex = evo::testing::chaser();
    auto untouched = state;
    untouched.reward = 1;
    const auto kept = untouched;
    reflex.reinforce(rest, untouched, action, rate);
    CHECK(reflex.genome() == evo::testing::chaser().genome());
    CHECK(untouched == kept);
}

TEST_CASE("a mind rewarded again and again for turning left at a patch turns left more") {
    // A converted chaser at a patch straight ahead hardly turns. At each meal it turned left
    // (as an exploring creature might) and is rewarded at its next decision; between meals it
    // wanders away from the patch. Its learned brain turns left at the patch after a few meals;
    // the same mind without reward stays as it was.
    evo::Senses patch{};
    patch[evo::senses::attractor_forward] = 1;
    patch[evo::senses::attractor_near] = 0.8f;
    const evo::Senses away{};
    const auto left_at_patch = [&](const evo::Brain &brain) {
        evo::MindState rest;
        return brain.decide(patch, rest, {}).left;
    };
    const auto lived = [&](float reward, int meals) {
        auto brain = evo::testing::chaser().as(BrainKind::mind);
        evo::MindState state;
        constexpr float rate = 0.1f;
        const auto decide = [&](const evo::Senses &senses, std::optional<float> turned) {
            const auto earlier = state;
            auto done = brain.decide(senses, state, {});
            if (turned)
                done.left = *turned;
            brain.reinforce(earlier, state, done, rate);
        };
        std::vector<float> lefts{left_at_patch(brain)};
        for (int meal = 0; meal < meals; ++meal) {
            decide(patch, 1.f);
            state.reward += reward;
            for (int step = 0; step < 4; ++step)
                decide(away, std::nullopt);
            lefts.push_back(left_at_patch(brain));
        }
        return lefts;
    };
    const auto rewarded = lived(1, 6);
    CHECK(std::abs(rewarded.front()) < 0.05f);
    // Every meal turns it further left, and after six it clearly turns.
    for (std::size_t meal = 1; meal < rewarded.size(); ++meal)
        CHECK(rewarded[meal] > rewarded[meal - 1]);
    CHECK(rewarded.back() > rewarded.front() + 0.3f);
    const auto unrewarded = lived(0, 6);
    CHECK(unrewarded.back() == unrewarded.front());
}

TEST_CASE("a long life of reward at the highest rate stays finite and within its bounds") {
    // A grown mind rewarded with large and random rewards for 20,000 decisions at rate 1.
    auto mind = grown_mind(3);
    std::mt19937 random(5);
    evo::MindState state;
    for (int decision = 0; decision < 20'000; ++decision) {
        const auto earlier = state;
        const auto done = mind.decide(random_senses(random), state, {}, random_objects(random, 2));
        state.reward = 50 * kinetra::uniform_signed_unit(random);
        mind.reinforce(earlier, state, done, 1);
        REQUIRE(std::abs(state.surprise) <= evo::reward::surprise_limit);
    }
    for (std::size_t gene = output_start; gene < output_end; ++gene) {
        CHECK(std::isfinite(mind.genome()[gene]));
        CHECK(std::abs(mind.genome()[gene]) <= evo::reward::weight_limit);
    }
    for (const float number : state.critic)
        CHECK(std::abs(number) <= evo::reward::weight_limit);
    for (const float trace : state.traces)
        CHECK(std::abs(trace) <= 1 / (1 - evo::reward::trace_decay) + 1e-3f);
}

TEST_CASE("reward needs a world of minds") {
    evo::WorldSettings settings;
    settings.reward_rate = 0.05f;
    CHECK_THROWS_WITH_AS(evo::World(settings, 1, wanderers(2)), doctest::Contains("world of minds"),
                         std::invalid_argument);
    settings.brain_kind = BrainKind::mind;
    settings.reward_rate = -1;
    CHECK_THROWS_AS(evo::World(settings, 1, wanderers(2)), std::invalid_argument);
}

TEST_CASE("with reward a mind's learned output weights change, its born brain does not, and a child "
          "starts from its parent's born brain") {
    evo::WorldSettings settings;
    settings.brain_kind = BrainKind::mind;
    settings.reward_rate = 0.05f;
    evo::World world(settings, 42, wanderers(2));
    std::vector<evo::Brain> born;
    for (const auto &creature : world.creatures())
        born.push_back(creature.brain);
    bool child_checked = false;
    for (int tick = 0; tick < 1800 && !child_checked; ++tick) {
        const auto births = world.tally().births;
        std::map<std::uint32_t, evo::Creature> before;
        for (const auto &creature : world.creatures())
            before.emplace(creature.id, creature);
        world.tick();
        if (world.tally().births == births)
            continue;
        for (const auto &child : world.creatures()) {
            if (before.contains(child.id))
                continue;
            // A child starts at rest with its born brain, and that brain is its parent's born
            // brain mutated, not what its parent learned.
            CHECK(child.learned.genome() == child.brain.genome());
            CHECK(child.mind == evo::MindState{});
            const auto found = before.find(child.parent);
            REQUIRE(found != before.end());
            const auto &parent = found->second;
            int learned = 0, as_born = 0, as_learned = 0;
            for (std::size_t gene = output_start; gene < output_end; ++gene) {
                if (parent.learned.genome()[gene] == parent.brain.genome()[gene])
                    continue;
                ++learned;
                as_born += child.brain.genome()[gene] == parent.brain.genome()[gene];
                as_learned += child.brain.genome()[gene] == parent.learned.genome()[gene];
            }
            if (learned == 0)
                continue;
            CHECK(as_born > learned / 2);
            CHECK(as_learned == 0);
            child_checked = true;
        }
    }
    CHECK(child_checked);
    // Every founder still alive kept its born brain; what it learned differs only in its
    // output weights.
    int changed = 0;
    for (const auto &creature : world.creatures()) {
        if (creature.generation != 0)
            continue;
        const auto &learned = creature.learned.genome(), &brain = creature.brain.genome();
        for (std::size_t gene = 0; gene < brain.size(); ++gene)
            if (gene < output_start || gene >= output_end)
                CHECK(learned[gene] == brain[gene]);
        changed += learned != brain;
    }
    CHECK(changed > 0);
    for (const auto &creature : world.creatures())
        if (creature.generation == 0)
            CHECK(std::ranges::any_of(
                born, [&](const evo::Brain &brain) { return brain.genome() == creature.brain.genome(); }));
}

TEST_CASE("a world with reward stored mid-life goes on tick for tick with its critics and traces") {
    auto settings = evo::with_patches({});
    settings.brain_kind = BrainKind::mind;
    settings.reward_rate = 0.05f;
    const std::vector<evo::Founder> founders{{grown_mind(6), 0}, {grown_mind(7), 1}};
    evo::World world(settings, 8, founders);
    run(world, 600);
    REQUIRE(std::ranges::any_of(world.creatures(), [](const evo::Creature &creature) {
        return creature.mind.critic != decltype(creature.mind.critic){};
    }));
    const auto text = stored(world);
    auto again = restored(text, settings);
    CHECK(stored(again) == text);
    CHECK(rewarded_fingerprint(again) == rewarded_fingerprint(world));
    run(world, 600);
    run(again, 600);
    CHECK(rewarded_fingerprint(again) == rewarded_fingerprint(world));
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a world of minds without reward stores no critic, and reads one of step 2 at zero") {
    auto settings = evo::testing::bare(2, 0);
    settings.brain_kind = BrainKind::mind;
    evo::World world(settings, 3, std::vector<evo::Founder>{{grown_mind(2), 0}});
    run(world, 60);
    const auto text = stored(world);
    // The first creature's mind is its line's last word: 48 numbers, as step 2 wrote them.
    const auto line = text.find("\nc ");
    const auto end = text.find('\n', line + 1);
    CHECK(end - (text.rfind(' ', end) + 1) == 48 * 8);
    const auto again = restored(text);
    CHECK(again.creatures().front().mind == world.creatures().front().mind);
    CHECK(again.creatures().front().mind.critic == decltype(evo::MindState::critic){});
}

TEST_CASE("a seeded world of minds with reward is the recorded one on every platform") {
    evo::WorldSettings settings;
    settings.brain_kind = BrainKind::mind;
    settings.reward_rate = 0.05f;
    evo::World world(settings, 42, wanderers(2));
    run(world, 900);
    CHECK(world.tally().births > 0);
    // The world without reward holds 108 here.
    CHECK(world.creatures().size() == 107);
    CHECK(rewarded_fingerprint(world) == 5019951810547570903u);
}
