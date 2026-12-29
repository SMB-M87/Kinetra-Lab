#include "evo/births_deaths.h"
#include "evo/genes.h"
#include "evo/inspection.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <random>
#include <string>
#include <vector>

using namespace evo::testing;

namespace {
evo::WorldSettings settlers() {
    auto settings = bare(3, 0);
    settings.settling = true;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    return settings;
}

const std::vector<evo::Founder> founders{{chaser(), 0}};
}

TEST_CASE("the goal in words names what the goal's line points at, and what the creature carries (#1202)") {
    auto settings = bare(1, 0);
    evo::World alone(settings, 1, founders);
    CHECK(evo::goal_words(alone, alone.creatures().front()) == "No goal in reach");
    settings.food_at_start = 60;
    evo::World fed(settings, 1, founders);
    REQUIRE(fed.attractor_of(fed.creatures().front()));
    CHECK(evo::goal_words(fed, fed.creatures().front()) == "To food");

    auto wide = bare(2, 1);
    wide.sense.radii = 64;
    const std::vector<evo::Founder> both{{chaser(), 0}, {chaser(), 0, evo::Role::hunter}};
    const evo::World hunted(wide, 5, both);
    const auto hunter = std::ranges::find(hunted.creatures(), evo::Role::hunter, &evo::Creature::role);
    REQUIRE(hunter != hunted.creatures().end());
    REQUIRE(hunted.attractor_of(*hunter));
    CHECK(evo::goal_words(hunted, *hunter) == "To its prey");
    CHECK(evo::sense_bars(hunted, *hunter, evo::brain_state(hunted, *hunter).felt)[evo::food_bar].label ==
          "PREY  2 SEEN");
}

TEST_CASE("a settler's goal in words is never left without a place, and says its load (#1202)") {
    evo::World world(settlers(), 4, founders);
    bool loose = false, loaded = false;
    for (int second = 0; second < 90; ++second) {
        run(world, evo::ticks_per_second(world.settings()));
        for (const auto &creature : world.creatures()) {
            const auto words = evo::goal_words(world, creature);
            CAPTURE(words);
            CHECK(words.size() <= 48);
            loose = loose || words.starts_with("To loose wood") || words.starts_with("To loose stone");
            const bool carries = creature.carried[0] + creature.carried[1] > 0;
            CHECK((words.find(", carrying ") != std::string::npos) == carries);
            loaded = loaded || carries;
        }
    }
    CHECK(loose);
    CHECK(loaded);
}

TEST_CASE("the four sense bars count what lies in reach and are as full as it is near (#1202)") {
    auto settings = bare(1, 0);
    settings.food_at_start = 200;
    settings.rocks = 6;
    const evo::World world(settings, 3, founders);
    const auto &creature = world.creatures().front();
    const auto state = evo::brain_state(world, creature);
    const auto bars = evo::sense_bars(world, creature, state.felt);
    CHECK(bars[evo::food_bar].label.starts_with("FOOD  "));
    CHECK(bars[evo::food_bar].label.ends_with(" SEEN"));
    CHECK(bars[evo::hunters_bar].label == "HUNTERS  0");
    CHECK(bars[evo::hunters_bar].share == 0);
    CHECK(bars[evo::heard_bar].label == "HEARD  0");
    CHECK(bars[evo::heard_bar].share == 0);
    const float reach = settings.creature_radius * creature.body.size * (1 + settings.sense.radii);
    const auto seen = std::ranges::count_if(world.food(), [&](kinetra::Vec2 piece) {
        return kinetra::distance(piece, creature.position) < reach;
    });
    CHECK(bars[evo::food_bar].label == "FOOD  " + std::to_string(seen) + " SEEN");
    CHECK((bars[evo::food_bar].share > 0) == (seen > 0));
    for (const auto &bar : bars) {
        CHECK(bar.share >= 0);
        CHECK(bar.share <= 1);
    }
    const evo::World empty(bare(1, 0), 3, founders);
    CHECK(evo::sense_bars(empty, empty.creatures().front(), {})[evo::food_bar].share == 0);
}

TEST_CASE(
    "the food bar of a single piece is as full as the piece is near: three quarters at a quarter of the "
    "reach, a quarter at three quarters, empty beyond it (#1202)") {
    auto settings = bare(1, 0);
    settings.food_at_start = 1;
    const evo::World world(settings, 3, founders);
    REQUIRE(world.food().size() == 1);
    auto creature = world.creatures().front();
    const float reach = settings.creature_radius * creature.body.size * (1 + settings.sense.radii);
    const auto share_at = [&](float distance) {
        creature.position = world.food().front() + kinetra::Vec2{distance, 0};
        return evo::sense_bars(world, creature, {})[evo::food_bar].share;
    };
    CHECK(share_at(reach / 4) == doctest::Approx(0.75f));
    CHECK(share_at(3 * reach / 4) == doctest::Approx(0.25f));
    CHECK(share_at(1.1f * reach) == 0);
}

TEST_CASE("the brain at work holds one row per sense group, its strongest value and its working lines "
          "(#1202)") {
    evo::Senses felt{};
    felt[evo::senses::attractor_forward] = 0.4f;
    felt[evo::senses::attractor_left] = -0.8f;
    felt[evo::senses::neighbors + 3] = 0.5f;
    const auto brain = chaser();
    const auto thought = brain.think(felt);
    const auto work = evo::brain_at_work(brain.genome(), felt, thought.hidden, thought.action);
    CHECK(work.inputs[0] == doctest::Approx(-0.8f));
    CHECK(work.inputs[1] == 0);
    CHECK(work.inputs[3] == doctest::Approx(0.5f));
    CHECK(work.weights_in[0][0] == 4);
    CHECK(work.weights_in[0][1] == 4);
    CHECK(work.weights_in[3][0] == 0);
    CHECK(work.work_in[0][0] == doctest::Approx(1.6f));
    CHECK(work.work_in[0][1] == doctest::Approx(-3.2f));
    CHECK(work.work_in[3][0] == 0);
    CHECK(work.weights_out[0][0] == 4);
    CHECK(work.work_out[0][0] == doctest::Approx(4 * thought.hidden[0]));
    CHECK(work.work_out[1][1] == doctest::Approx(4 * thought.hidden[1]));
    CHECK(work.outputs[0] == thought.action.forward);
    CHECK(work.outputs[2] == thought.action.call);
}

TEST_CASE("a sense bar is empty exactly when it counts nothing, and food in reach fills it more the nearer "
          "it is, for every creature of a crowded world with rocks and hunters (#1202)") {
    std::mt19937 random(5);
    auto settings = bare(24, 5);
    settings.half_extents = {30, 25};
    settings.rocks = 8;
    settings.food_at_start = 200;
    settings.food_per_second = 20;
    const std::vector<evo::Founder> crowd{
        {evo::Brain::random(random, 0.6f), 0}, {chaser(), 1}, {chaser(), 2, evo::Role::hunter}};
    evo::World world(settings, 9, crowd);
    std::array<std::size_t, evo::sense_bar_count> full{}, empty{};
    for (int second = 0; second < 20; ++second) {
        run(world, evo::ticks_per_second(world.settings()));
        for (const auto &creature : world.creatures()) {
            const auto bars = evo::sense_bars(world, creature, evo::brain_state(world, creature).felt);
            for (const auto bar : {evo::food_bar, evo::rocks_bar, evo::hunters_bar, evo::heard_bar}) {
                const auto &[label, share] = bars[bar];
                CAPTURE(second);
                CAPTURE(creature.id);
                CAPTURE(label);
                CAPTURE(share);
                const auto digits = label.find_first_of("0123456789");
                REQUIRE(digits != std::string::npos);
                const bool some = std::stoi(label.substr(digits)) > 0;
                CHECK((share > 0) == some);
                CHECK(share <= 1);
                ++(some ? full : empty)[bar];
            }
        }
    }
    for (const auto bar : {evo::food_bar, evo::rocks_bar, evo::hunters_bar}) {
        CAPTURE(bar);
        CHECK(full[bar] > 0);
        CHECK(empty[bar] > 0);
    }
}

TEST_CASE("the ROCKS bar counts the sides of the world's border in reach: none in the middle, one at an edge "
          "and two in a corner (#1202)") {
    auto settings = bare(1, 0);
    settings.half_extents = {12, 10};
    settings.rocks = 0;
    evo::World world(settings, 3, std::vector<evo::Founder>{{chaser(), 0}});
    const auto label_at = [&](kinetra::Vec2 at) {
        auto creature = world.creatures().front();
        creature.position = at;
        const auto [label, share] =
            evo::sense_bars(world, creature, world.senses_of(creature))[evo::rocks_bar];
        CHECK((share > 0) == (label != "ROCKS  0"));
        return label;
    };
    CHECK(label_at({0, 0}) == "ROCKS  0");
    CHECK(label_at({11.5f, 0}) == "ROCKS  1");
    CHECK(label_at({0, -9.5f}) == "ROCKS  1");
    CHECK(label_at({11.5f, -9.5f}) == "ROCKS  2");
}

TEST_CASE("a brain with one weight from one sense to one action works along that line alone, for every sense "
          "and every action (#1202)") {
    const auto group_of = [](std::size_t sense) {
        std::size_t group = 0;
        while (sense >= evo::sense_groups[group].first + evo::sense_groups[group].count)
            ++group;
        return group;
    };
    for (std::size_t sense = 0; sense < evo::senses::count; ++sense) {
        const std::size_t unit = sense % evo::hidden_count, output = sense % evo::output_count;
        CAPTURE(sense);
        evo::Genome genome{};
        genome[unit * (evo::senses::count + 1) + sense] = -2;
        genome[(evo::senses::count + 1) * evo::hidden_count + output * (evo::hidden_count + 1) + unit] = 3;
        evo::Senses felt{};
        felt[sense] = 0.5f;
        const evo::Brain brain(genome);
        const auto thought = brain.think(felt);
        REQUIRE(thought.hidden[unit] < 0);
        const std::array<float, evo::output_count> action{thought.action.forward, thought.action.left,
                                                          thought.action.call};
        const auto work = evo::brain_at_work(brain.genome(), felt, thought.hidden, thought.action);
        for (std::size_t group = 0; group < evo::sense_groups.size(); ++group) {
            CAPTURE(group);
            const bool own = group == group_of(sense);
            CHECK(work.inputs[group] == (own ? 0.5f : 0.f));
            for (std::size_t to = 0; to < evo::hidden_count; ++to) {
                CHECK(work.weights_in[group][to] == (own && to == unit ? -2.f : 0.f));
                CHECK(work.work_in[group][to] == (own && to == unit ? -1.f : 0.f));
            }
        }
        for (std::size_t from = 0; from < evo::hidden_count; ++from)
            for (std::size_t to = 0; to < evo::output_count; ++to) {
                const bool own = from == unit && to == output;
                CHECK(work.weights_out[from][to] == (own ? 3.f : 0.f));
                CHECK(work.work_out[from][to] == (own ? 3 * thought.hidden[unit] : 0.f));
            }
        CHECK(work.outputs == action);
    }
}

TEST_CASE("the brain now shows the decision a creature acts on, from one decision to the next, for a reflex "
          "brain and for a mind that remembers (#630)") {
    for (const auto kind : {evo::BrainKind::reflex, evo::BrainKind::mind}) {
        CAPTURE(evo::brain_kind_name(kind));
        auto settings = bare(6, 0);
        settings.brain_kind = kind;
        settings.food_at_start = 60;
        std::mt19937 random(7);
        evo::World world(settings, 3, std::vector<evo::Founder>{{evo::Brain::random(random, 0.8f, kind), 0}});
        int between_decisions = 0;
        for (int tick = 0; tick < 60; ++tick) {
            world.tick();
            for (const auto &creature : world.creatures()) {
                CAPTURE(creature.id);
                const auto now = evo::brain_now(creature);
                CHECK(now.outputs ==
                      std::array{creature.action.forward, creature.action.left, creature.action.call});
                CHECK(now.inputs[1] == creature.felt[evo::senses::speed]);
                CHECK(now.inputs[2] == creature.felt[evo::senses::hunger]);
                CHECK(now.hidden == (kind == evo::BrainKind::mind
                                         ? evo::hidden_values(creature.mind)
                                         : creature.learned.think(creature.felt).hidden));
                between_decisions += evo::brain_state(world, creature).felt != creature.felt;
            }
        }
        CHECK(between_decisions > 0);
    }
}

TEST_CASE("up close a creature's energy and age are shares of what its own body can hold and live (#630)") {
    auto settings = bare(1, 0);
    settings.lifespan = 40;
    const evo::World fresh(settings, 1, founders);
    const float most = evo::most_energy(fresh.creatures().front(), settings);
    for (const float share : {0.25f, 0.5f, 1.f}) {
        const auto world = with_energy(fresh, 0, share * most);
        CHECK(evo::creature_details(world, world.creatures().front()).energy == doctest::Approx(share));
    }

    auto grown = fresh.creatures().front();
    grown.body.size = 1.5f;
    const float lifetime = settings.lifespan * evo::lifetime_of(grown.body);
    REQUIRE(lifetime != settings.lifespan);
    grown.age = 0.5f * lifetime;
    const auto halfway = evo::creature_details(fresh, grown);
    CHECK(halfway.lived == doctest::Approx(0.5f));
    CHECK(halfway.seconds == grown.age);
    grown.age = 2 * lifetime;
    CHECK(evo::creature_details(fresh, grown).lived == 1);
}

TEST_CASE("up close a creature hears the caller it decided on, as loud as its brain got it, and none that is "
          "gone (#630)") {
    const evo::World world(bare(2, 0), 1, founders);
    auto listener = world.creatures()[0];
    const auto caller = world.creatures()[1].id;
    CHECK_FALSE(evo::creature_details(world, listener).heard);

    listener.heard_from = caller;
    listener.felt[evo::senses::heard_loud] = 0.4f;
    const auto heard = evo::creature_details(world, listener).heard;
    REQUIRE(heard);
    CHECK(heard->caller == caller);
    CHECK(heard->loud == 0.4f);

    listener.felt[evo::senses::heard_loud] = 0;
    CHECK_FALSE(evo::creature_details(world, listener).heard);
    listener.felt[evo::senses::heard_loud] = 0.4f;
    listener.heard_from = 9999;
    CHECK_FALSE(evo::creature_details(world, listener).heard);
}

TEST_CASE("a creature that dies of age dies as its share of life lived reaches one, whatever its body, and "
          "one that starves as its energy reaches zero (#630)") {
    for (const float size : {0.6f, 1.f, 1.8f})
        for (const bool starves : {false, true}) {
            CAPTURE(size);
            CAPTURE(starves);
            auto settings = bare(1, 0);
            settings.lifespan = starves ? 1000.f : 3.f;
            settings.rest_cost = starves ? 1.f : 1e-4f;
            settings.speed_cost = settings.call_cost = 0;
            evo::Founder founder{evo::testing::steady(0, 0), 0};
            founder.body.size = size;
            evo::World world(settings, 1, std::vector{founder});
            const auto id = world.creatures().front().id;
            evo::CreatureDetails last;
            int ticks = 0;
            for (; ticks < 60 * 60; ++ticks) {
                const auto *creature = evo::creature_with(world.creatures(), id);
                if (!creature)
                    break;
                last = evo::creature_details(world, *creature);
                CHECK(last.lived < 1);
                CHECK(last.energy > 0);
                world.tick();
            }
            REQUIRE(ticks < 60 * 60);
            CHECK((last.lived > 0.98f) == !starves);
            CHECK((last.energy < 0.05f) == starves);
        }
}
