#include "evo/application.h"
#include "evo/code.h"
#include "evo/configuration.h"
#include "evo/destination.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/saves.h"
#include "test_worlds.h"

#include <doctest/doctest.h>
#include <kinetra_lab/storage.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {
std::string stored(const evo::World &world) {
    std::ostringstream text;
    world.store(text);
    return text.str();
}

evo::WorldSettings short_line() {
    auto settings = evo::one_line_settings();
    settings.food_per_second = 0;
    return settings;
}

std::vector<evo::Founder> line_founders() {
    return evo::graduate_founders(evo::stored_schools());
}

std::string code_of(const evo::Creature &creature) {
    return evo::encode(creature.brain, creature.role, creature.body, creature.temperament, creature.mutation);
}

void run(evo::Application &application, int frames) {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    for (int frame = 0; frame < frames; ++frame)
        application.advance(1.0 / 60, {}, camera);
}

void run_out(evo::Application &application) {
    application.ups = 600;
    for (int frame = 0; frame < 6000 && !application.run_end(); ++frame)
        run(application, 1);
    REQUIRE(application.run_end());
    application.ups = evo::Application::real_time_ups;
}

evo::World visited(int lines) {
    auto world = evo::stored_open_world();
    for (int line = 0; line < lines; ++line)
        world.admit_line(line_founders().front(), "Zed");
    return world;
}
}

TEST_CASE("the living grazer with the most children leaves, and of a dead line the one with the most ever "
          "(#615)") {
    evo::World world(short_line(), 7, line_founders());
    evo::Leaver leaver;
    CHECK(leaver.of(world)->id == world.creatures().front().id);
    std::uint32_t most = 0, id = world.creatures().front().id;
    leaver.observe(world);
    while (!world.creatures().empty() && world.seconds() < 3600) {
        const auto *best = evo::most_children(world.creatures(), evo::Role::grazer);
        REQUIRE(best);
        CHECK(leaver.of(world) == best);
        if (best->children > most) {
            most = static_cast<std::uint32_t>(best->children);
            id = best->id;
        }
        world.tick();
        leaver.observe(world);
    }
    REQUIRE(world.creatures().empty());
    REQUIRE(most > 0);
    REQUIRE(leaver.of(world));
    CHECK(leaver.of(world)->id == id);
    CHECK(leaver.of(world)->children == most);
    leaver.clear();
    CHECK(leaver.of(world) == nullptr);
}

TEST_CASE("keeping the creature that leaves changes nothing in the run or its stored text (#615)") {
    evo::Application application(7, line_founders(), short_line());
    evo::World bare(short_line(), 7, line_founders());
    run(application, 1200);
    while (bare.ticks() < application.world().ticks())
        bare.tick();
    REQUIRE(application.leaver());
    CHECK(stored(application.world()) == stored(bare));
}

TEST_CASE("nobody leaves a world without a line to play, the open world among them (#615)") {
    evo::Application open(evo::stored_open_world());
    evo::Application meadow(3, line_founders());
    for (auto *application : {&open, &meadow}) {
        run(*application, 2);
        CHECK(application->leaver() == nullptr);
        CHECK_FALSE(evo::leaving_text(*application));
    }
}

TEST_CASE("the open world to walk into is the release's, or the newest one of your own that reads (#615)") {
    const auto release = stored(evo::stored_open_world());
    CHECK(stored(evo::open_world_destination(nullptr).world) == release);
    kinetra_lab::MemoryStore store;
    auto found = evo::open_world_destination(&store);
    CHECK(stored(found.world) == release);
    CHECK(found.entry.empty());
    CHECK(found.hunter);

    evo::saves::save_world(store, evo::World(evo::testing::bare(6, 0), 3, line_founders()),
                           "20261226-120000");
    CHECK(evo::open_world_destination(&store).entry.empty());

    auto own = evo::stored_open_world();
    const auto older = evo::saves::save_world(store, own, "20261224-120000");
    for (int tick = 0; tick < 5; ++tick)
        own.tick();
    const auto newer = evo::saves::save_world(store, own, "20261225-120000");
    found = evo::open_world_destination(&store);
    CHECK(found.entry == newer);
    CHECK(stored(found.world) == stored(own));

    const auto text = stored(own);
    REQUIRE(store.write(newer, text.substr(0, text.size() / 2)));
    found = evo::open_world_destination(&store);
    CHECK(found.entry == older);
    CHECK(stored(found.world) == release);
    store.remove(older);
    CHECK(evo::open_world_destination(&store).entry.empty());
}

TEST_CASE("a line whose run ended walks into the open world under its name, dead or alive (#615)") {
    evo::Application application(7, line_founders(), short_line());
    run_out(application);
    const std::string name(application.line_name());
    REQUIRE(application.leaver());
    CHECK(application.world().creatures().empty());
    const auto code = code_of(*application.leaver());
    const auto text = evo::leaving_text(application);
    REQUIRE(text);
    std::vector<std::string> commands;
    application.executed = [&](std::string_view line) { commands.emplace_back(line); };
    kinetra_lab::MemoryStore store;
    const auto walked = evo::walk_in(application, *text, &store);
    CHECK(walked.refused.empty());
    CHECK(commands == std::vector<std::string>{"send " + name + ' ' + code});
    const auto &world = application.world();
    CHECK(world.settings().habitat == evo::Habitat::open);
    REQUIRE(world.arrivals()[0]);
    CHECK(world.arrivals()[0]->name == name);
    CHECK(world.tally().newcomers == evo::newcomer_count);
    CHECK_FALSE(application.run_end());
    CHECK(application.leaver() == nullptr);
    REQUIRE(application.selected());
    CHECK(application.selected()->id == world.arrivals()[0]->first);
    CHECK(application.tool_available(evo::HandTool::food));
    CHECK(application.hunter_founder());
    const auto began = stored(world);
    run(application, 60);
    CHECK(stored(application.world()) != began);
    application.restart();
    CHECK_MESSAGE(stored(application.world()) == began, "RESTART begins with the line in it");
}

TEST_CASE("an open world that refuses says why, and the run and the kept world stay as they were (#615)") {
    evo::Application application(7, line_founders(), short_line());
    run_out(application);
    const auto text = evo::leaving_text(application);
    REQUIRE(text);
    const auto before = stored(application.world());
    kinetra_lab::MemoryStore store;
    const auto full = visited(4);
    const auto name = evo::saves::save_world(store, full, "20261225-120000");
    const auto walked = evo::walk_in(application, *text, &store);
    CHECK(walked.refused == std::string(application.line_name()) +
                                " cannot walk in: this world has no tribe left for another line.");
    CHECK(stored(application.world()) == before);
    CHECK(application.run_end());
    CHECK(application.leaver());
    CHECK(store.read(name) == stored(full));
    CHECK(evo::walk_in(application, "Yara", &store).refused.starts_with("This creature cannot walk in: "));
    CHECK(stored(application.world()) == before);
}
