#include "evo/application.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/tick_systems.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <kinetra/view/debug_steer.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using evo::testing::bare;
using evo::testing::run;

std::vector<evo::Founder> grazers() {
    return {{evo::testing::chaser(), 0}};
}

void switch_off(evo::World &world, std::string_view name) {
    REQUIRE(kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, name, false));
}

void compare(const evo::World &start, std::string_view name, int ticks,
             const std::function<bool(const evo::World &, const evo::World &)> &idle) {
    CAPTURE(name);
    auto on = start, off = start;
    switch_off(off, name);
    run(on, ticks);
    run(off, ticks);
    CHECK_FALSE_MESSAGE(idle(start, on), "the system shows what it does");
    CHECK_MESSAGE(idle(start, off), "a switched system does nothing");
    CHECK(off.ticks() == start.ticks() + static_cast<std::uint64_t>(ticks));
}

evo::World open_world() {
    std::istringstream in{std::string(evo::stored_open_world_text())};
    return evo::World::restored(in, {});
}

std::string with_rift_hits(const std::string &text, int hits) {
    const auto line = text.find("\nrift ") + 6;
    return text.substr(0, line) + std::to_string(hits) + text.substr(text.find(' ', line));
}

}

TEST_CASE("every system of Evo's tick has its own name, and the names are in the order of the tick (#993)") {
    std::vector<std::string> names;
    for (const auto &system : evo::tick_systems) {
        CHECK(system.index == names.size());
        names.push_back(kinetra::system_name(system));
    }
    CHECK(names == std::vector<std::string>{"decide", "prepare_tick", "move_and_eat", "part_bodies",
                                            "open_rift", "breed_and_die", "get_to_know", "grow_food",
                                            "work_camps", "decay_carcasses", "wear_ground", "grow_materials",
                                            "rescue", "count_drought", "count_flood", "advance_clock",
                                            "turn_night"});
    evo::World world(bare(2, 0), 1, grazers());
    CHECK_FALSE(kinetra::switch_system(world.tick_pipeline(), evo::tick_systems, "weather", false));
    CHECK(world.tick_pipeline().all_enabled());
}

TEST_CASE("a switched system of the living does nothing while the tick goes on (#993)") {
    auto settings = bare(12, 0);
    settings.food_at_start = 40;
    const evo::World fed(settings, 3, grazers());
    compare(fed, "decide", 12, [](const evo::World &, const evo::World &after) {
        return std::ranges::all_of(after.creatures(), [](const evo::Creature &creature) {
            return creature.action.forward == 0 && creature.action.left == 0;
        });
    });
    auto apart = settings;
    apart.bodies = false;
    compare(evo::World(apart, 3, grazers()), "move_and_eat", 30,
            [](const evo::World &before, const evo::World &after) {
                return std::ranges::equal(before.creatures(), after.creatures(),
                                          [](const evo::Creature &one, const evo::Creature &other) {
                                              return one.position == other.position && one.age == other.age &&
                                                     one.energy == other.energy;
                                          });
            });
    evo::World through(apart, 3, grazers());
    run(through, 400);
    compare(fed, "part_bodies", 400, [&](const evo::World &, const evo::World &after) {
        return evo::testing::pulse(after) == evo::testing::pulse(through);
    });
    auto rich = settings;
    rich.birth_energy = 1;
    rich.breed_energy = 1.5f;
    compare(evo::World(rich, 3, grazers()), "breed_and_die", 60,
            [](const evo::World &, const evo::World &after) {
                return after.tally().births == 0 && after.creatures().size() == 12;
            });
    auto rescued = bare(1, 0);
    rescued.rescue_below = 6;
    compare(evo::World(rescued, 3, grazers()), "rescue", 120,
            [](const evo::World &, const evo::World &after) { return after.tally().rescued == 0; });
}

TEST_CASE("a switched system of the ground does nothing while the tick goes on (#993)") {
    auto settings = bare(0, 0);
    settings.food_per_second = 14;
    compare(evo::World(settings, 3, grazers()), "grow_food", 60,
            [](const evo::World &, const evo::World &after) { return after.food().empty(); });
    settings.ecology = evo::Ecology::flow;
    compare(evo::World(settings, 3, grazers()), "grow_food", 60,
            [](const evo::World &before, const evo::World &after) {
                return before.plants()->ledger().plants == after.plants()->ledger().plants;
            });
    auto open = open_world();
    REQUIRE_FALSE(open.camps().empty());
    switch_off(open, "move_and_eat");
    compare(open, "work_camps", 600, [](const evo::World &before, const evo::World &after) {
        return std::ranges::equal(before.camps(), after.camps(),
                                  [](const evo::Camp &one, const evo::Camp &other) {
                                      return one.fire == other.fire && one.burn_left == other.burn_left;
                                  });
    });
    auto settling = bare(0, 0);
    settling.settling = true;
    compare(evo::World(settling, 3, grazers()), "grow_materials", 120,
            [](const evo::World &, const evo::World &after) { return after.materials().empty(); });
    evo::World dry(bare(2, 0), 3, grazers());
    REQUIRE(dry.start_drought());
    compare(dry, "count_drought", 60, [](const evo::World &before, const evo::World &after) {
        return before.drought_ticks() == after.drought_ticks();
    });
    auto nights = bare(2, 0);
    nights.night.on = true;
    nights.night.day_seconds = 1;
    nights.night.edge = 2;
    compare(evo::World(nights, 3, grazers()), "turn_night", 90,
            [](const evo::World &, const evo::World &after) {
                return after.tally().nights == 0 && after.creatures().size() == 2;
            });
}

TEST_CASE("the rift opens only while its system runs (#993)") {
    auto settings = bare(1, 0);
    settings.habitat = evo::Habitat::rift;
    const evo::World whole(settings, 3, grazers());
    std::istringstream in(with_rift_hits(evo::testing::stored(whole), evo::rift_hits_to_open));
    const auto worn = evo::World::restored(in, settings);
    REQUIRE(worn.rift_gate());
    compare(worn, "open_rift", 1,
            [](const evo::World &, const evo::World &after) { return after.rift_gate().has_value(); });
}

TEST_CASE("the SYSTEMS rows switch the world's systems, the status names what is off, and RESTART keeps the "
          "switches (#993)") {
    evo::Application application(1, grazers(), bare(4, 0));
    const auto row_of = [&](std::string_view label) {
        auto rows = application.debug_entries();
        const auto found = std::ranges::find(rows, label, &kinetra::DebugEntry::label);
        REQUIRE(found != rows.end());
        return *found;
    };
    CHECK(application.status().find("systems off") == std::string::npos);
    row_of("SYSTEMS").action();
    row_of("GROW FOOD").action();
    row_of("RESCUE").action();
    CHECK_FALSE(row_of("GROW FOOD").active());
    CHECK(application.status().ends_with(" systems off: GROW FOOD, RESCUE"));
    application.restart();
    CHECK(application.world().ticks() == 0);
    CHECK_FALSE(row_of("RESCUE").active());
    row_of("GROW FOOD").action();
    row_of("RESCUE").action();
    CHECK(application.world().tick_pipeline().all_enabled());
}

TEST_CASE(
    "with any one system off a world lives on, keeps any plants in balance and resumes the same (#993)") {
    auto hunted = bare(12, 3);
    hunted.food_at_start = 40;
    hunted.food_per_second = 10;
    hunted.ecology = evo::Ecology::flow;
    const std::vector<evo::Founder> both{{evo::testing::chaser(), 0},
                                         {evo::testing::chaser(), 1, evo::Role::hunter}};
    const std::vector<evo::World> starts{evo::World(hunted, 5, both), open_world()};
    for (std::size_t start = 0; start < starts.size(); ++start)
        for (const auto &system : evo::tick_systems) {
            if (!system.row)
                continue;
            CAPTURE(start);
            CAPTURE(system.label);
            auto world = starts[start];
            switch_off(world, kinetra::system_name(system));
            run(world, 90);
            CHECK(world.ticks() == starts[start].ticks() + 90);
            if (const auto *plants = world.plants()) {
                CHECK(plants->ledger().energy_error() == 0);
                CHECK(plants->ledger().grain_error() == 0);
            }
            std::istringstream in(evo::testing::stored(world));
            auto copy = evo::World::restored(in, world.settings());
            run(world, 30);
            run(copy, 30);
            CHECK(evo::testing::stored(copy) == evo::testing::stored(world));
        }
}
