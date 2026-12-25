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

TEST_CASE("a creature's file walks into the open world that is running, and up to four of them (#615)") {
    evo::Application application(evo::stored_open_world());
    const auto world = evo::stored_open_world();
    const auto &creatures = world.creatures();
    const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != creatures.end());
    std::vector<std::string> commands;
    application.executed = [&](std::string_view line) { commands.emplace_back(line); };
    run(application, 60);
    const auto ticks = application.world().ticks();
    for (const std::string name : {"Yara", "Zed", "Sami", "Noor"}) {
        CAPTURE(name);
        CHECK(evo::let_in(application, evo::newcomer_text(name, *grazer)).empty());
        CHECK(application.world().ticks() == ticks);
        CHECK(application.selected_name() == name);
        CHECK(application.camera_locked());
    }
    CHECK(commands.size() == 4);
    CHECK(commands.front().starts_with("send Yara EVO"));
    CHECK(application.newcomers().size() == 4);
    const auto before = stored(application.world());
    CHECK(evo::let_in(application, evo::newcomer_text("Fifth", *grazer)) ==
          "Fifth cannot walk in: this world has no tribe left for another line.");
    CHECK(stored(application.world()) == before);
    CHECK(commands.size() == 4);
}

TEST_CASE("a file that is no newcomer's is refused with its reason and changes nothing (#615)") {
    evo::Application open(evo::stored_open_world());
    evo::Application line(7, line_founders(), short_line());
    const auto world = evo::stored_open_world();
    const auto &creatures = world.creatures();
    const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != creatures.end());
    auto hunter = *grazer;
    hunter.role = evo::Role::hunter;
    const auto before = stored(open.world());
    CHECK(evo::let_in(open, "") ==
          "This creature cannot walk in: this holds no creature code, which starts with EVO.");
    CHECK(evo::let_in(open, "{\"format\": \"demo.scene\"}").starts_with("This creature cannot walk in: "));
    CHECK(evo::let_in(open, evo::newcomer_text("Rex", hunter)) ==
          "This creature cannot walk in: a hunter's line cannot be followed, so only a grazer walks in.");
    CHECK(evo::let_in(open, std::string(evo::newcomer_text_limit + 1, 'E'))
              .starts_with("This creature cannot walk in: a creature's file holds at most 4096 bytes"));
    CHECK(stored(open.world()) == before);
    const auto run_before = stored(line.world());
    CHECK(evo::let_in(line, evo::newcomer_text("Yara", *grazer)) ==
          "Yara cannot walk in: this world tells the story of one line, so no second line walks in.");
    CHECK(stored(line.world()) == run_before);
}

TEST_CASE("the selected creature is kept under its own name, its line's or its number (#615)") {
    evo::Application line(7, line_founders(), short_line());
    run(line, 2);
    line.follow(line.world().creatures().front().id);
    auto kept = evo::kept_creature(line);
    REQUIRE(kept);
    std::string lower(line.line_name());
    std::ranges::transform(lower, lower.begin(), [](char c) { return static_cast<char>(c - 'A' + 'a'); });
    CHECK(kept->file_name == "evo-" + lower + ".txt");
    CHECK(kept->text == evo::newcomer_text(line.line_name(), *line.selected()));
    line.rename_selected("Nova 7-B");
    kept = evo::kept_creature(line);
    REQUIRE(kept);
    CHECK(kept->file_name == "evo-nova-7-b.txt");
    const auto read = evo::read_newcomer(kept->text);
    CHECK(read.name == "Nova 7-B");
    CHECK(read.code == code_of(*line.selected()));
    line.clear_selection();
    CHECK_FALSE(evo::kept_creature(line));

    evo::Application open(visited(1));
    const auto &arrival = open.world().arrivals()[0];
    REQUIRE(arrival);
    open.follow(arrival->first + 1);
    REQUIRE(open.selected());
    CHECK_MESSAGE(evo::read_newcomer(evo::kept_creature(open)->text).name == "Zed",
                  "one of the line that does not carry the name keeps the line's");
    const auto &creatures = open.world().creatures();
    const auto own = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(own != creatures.end());
    open.follow(own->id);
    CHECK(evo::kept_creature(open)->file_name == "evo-grazer-" + std::to_string(own->id) + ".txt");
    evo::Application hunted(evo::stored_open_world());
    hunted.give_hunter_founder(evo::stored_open_world_hunter());
    hunted.set_view(evo::View::lab);
    hunted.touch(evo::HandTool::hunters, hunted.world().creatures().front().position + kinetra::Vec2{2, 0});
    const auto &pack = hunted.world().creatures();
    const auto hunter = std::ranges::find(pack, evo::Role::hunter, &evo::Creature::role);
    REQUIRE(hunter != pack.end());
    hunted.follow(hunter->id);
    CHECK_FALSE(evo::kept_creature(hunted));
}
