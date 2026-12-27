#include "evo/application.h"
#include "evo/births_deaths.h"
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
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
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

class FailingStore final : public kinetra_lab::Store {
  public:
    explicit FailingStore(bool lists) : lists_(lists) {}
    std::vector<std::string> closed;

  private:
    std::optional<std::string> load(const std::string &name) const override {
        if (std::ranges::find(closed, name) != closed.end())
            throw std::runtime_error("Cannot open " + name);
        return kept_.read(name);
    }
    bool save(const std::string &name, std::string_view text) override { return kept_.write(name, text); }
    void erase(const std::string &name) override { kept_.remove(name); }
    std::vector<kinetra_lab::StoreEntry> list() const override {
        if (!lists_)
            throw std::runtime_error("Cannot list the store");
        return kept_.entries();
    }

    bool lists_;
    kinetra_lab::MemoryStore kept_;
};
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

TEST_CASE("the open world goes on as the release's, whatever place, rules and speed the run had (#615)") {
    const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
    auto expected = evo::stored_open_world();
    expected.admit_line(evo::read_newcomer(text).founder, "Yara");
    const auto began = stored(expected);
    for (int tick = 0; tick < 120; ++tick)
        expected.tick();
    const auto later = stored(expected);
    for (const auto start : {evo::Region::meadow, evo::Region::maze, evo::Region::rift, evo::Region::river}) {
        CAPTURE(evo::region_name(start));
        evo::Application application(7, line_founders(), evo::regions_settings(start));
        application.change_rule(evo::LiveRule::food, 0.5f);
        application.change_rule(evo::LiveRule::mutation, 0.25f);
        application.change_rule(evo::LiveRule::hunters, 3);
        application.change_rule(evo::LiveRule::speed, 4);
        run(application, 90);
        CHECK(evo::walk_in(application, text, nullptr).refused.empty());
        CHECK(stored(application.world()) == began);
        for (const auto rule : {evo::LiveRule::food, evo::LiveRule::mutation, evo::LiveRule::hunters})
            CHECK(application.rule(rule) == application.own_rule(rule));
        while (application.world().ticks() < expected.ticks())
            run(application, 1);
        CHECK(application.world().ticks() == expected.ticks());
        CHECK(stored(application.world()) == later);
    }
}

TEST_CASE("a line joins the earlier ones in the newest world of your own, which stays as stored (#615)") {
    evo::Application application(7, line_founders(), short_line());
    run_out(application);
    const auto text = evo::leaving_text(application);
    REQUIRE(text);
    const std::string name(application.line_name());
    auto own = visited(2);
    for (int tick = 0; tick < 30; ++tick)
        own.tick();
    kinetra_lab::MemoryStore store;
    evo::saves::save_world(store, evo::stored_open_world(), "20261224-120000");
    const auto entry = evo::saves::save_world(store, own, "20261225-120000");
    const auto walked = evo::walk_in(application, *text, &store);
    CHECK(walked.refused.empty());
    CHECK(walked.entry == entry);
    const auto &world = application.world();
    CHECK(world.ticks() == own.ticks());
    CHECK(world.creatures().size() == own.creatures().size() + evo::newcomer_count);
    REQUIRE(world.arrivals()[2]);
    CHECK(world.arrivals()[0]->name == "Zed");
    CHECK(world.arrivals()[1]->name == "Zed");
    CHECK(world.arrivals()[2]->name == name);
    CHECK(world.arrivals()[2]->tick == own.ticks());
    REQUIRE(application.selected());
    CHECK(application.selected()->id == world.arrivals()[2]->first);
    CHECK(application.selected()->tribe == evo::first_newcomer_tribe + 2);
    CHECK(application.selected_name() == name);
    REQUIRE(application.newcomers().size() == 3);
    CHECK(application.newcomers()[0].watched == own.ticks());
    run(application, 60);
    CHECK(store.read(entry) == stored(own));
    CHECK(store.entries().size() == 2);
}

TEST_CASE("RESTART goes back to before a file came in, and the file can come in again (#615)") {
    const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
    evo::Application application(evo::stored_open_world());
    run(application, 30);
    const auto moment = application.world().ticks();
    REQUIRE(evo::let_in(application, text).empty());
    const auto entered = stored(application.world());
    run(application, 60);
    application.restart();
    CHECK(stored(application.world()) == stored(evo::stored_open_world()));
    CHECK(application.newcomers().empty());
    CHECK(application.line_end() == nullptr);
    CHECK_FALSE(application.selected());
    while (application.world().ticks() < moment)
        run(application, 1);
    REQUIRE(application.world().ticks() == moment);
    CHECK(evo::let_in(application, text).empty());
    CHECK(stored(application.world()) == entered);
    REQUIRE(application.newcomers().size() == 1);
    CHECK(application.newcomers()[0].most == evo::newcomer_count);
}

TEST_CASE("a line's end stops the world at its own tick at any speed, and after RESTART it is told anew "
          "(#615)") {
    evo::WorldSettings brief;
    brief.lifespan = 5;
    auto founder = line_founders().front();
    founder.brain = evo::Brain(evo::BrainKind::reflex,
                               std::vector<float>(evo::gene_count_of(evo::BrainKind::reflex), 0.f));
    auto world = evo::stored_open_world(brief);
    world.admit_line(founder, "Yara");
    auto alone = world;
    const auto of_line = [&] {
        return std::ranges::any_of(alone.creatures(), [](const evo::Creature &creature) {
            return creature.tribe == evo::first_newcomer_tribe;
        });
    };
    while (of_line())
        alone.tick();
    evo::Application application(std::move(world));
    application.stop_at_end = true;
    for (const std::uint64_t speed : {evo::Application::real_time_ups, std::uint64_t{1020}}) {
        CAPTURE(speed);
        application.ups = speed;
        for (int frame = 0; frame < 6000 && !application.line_end(); ++frame)
            run(application, 1);
        REQUIRE(application.line_end());
        CHECK(application.ended());
        CHECK(application.line_end()->tick == alone.ticks());
        CHECK(application.world().ticks() == alone.ticks());
        CHECK(application.line_end()->line.ended == alone.ticks());
        CHECK(application.line_end()->line.living == 0);
        run(application, 30);
        CHECK(application.world().ticks() == alone.ticks());
        application.restart();
        CHECK(application.line_end() == nullptr);
        CHECK_FALSE(application.ended());
        REQUIRE(application.newcomers().size() == 1);
        CHECK(application.newcomers()[0].living == evo::newcomer_count);
        CHECK_FALSE(application.newcomers()[0].ended);
    }
}

TEST_CASE("a kept creature let in and kept again is the same file, under the name you gave it (#615)") {
    evo::Application application(evo::stored_open_world());
    run(application, 2);
    const auto &creatures = application.world().creatures();
    const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != creatures.end());
    application.follow(grazer->id);
    application.rename_selected("Big Bob-2");
    const auto first = evo::kept_creature(application);
    REQUIRE(first);
    CHECK(first->file_name == "evo-big-bob-2.txt");
    CHECK(first->text.starts_with("Big Bob-2 EVO"));
    REQUIRE(evo::let_in(application, first->text).empty());
    CHECK(application.selected_name() == "Big Bob-2");
    const auto line = evo::first_newcomer_tribe;
    std::size_t copies = 0;
    for (const auto &creature : application.world().creatures())
        if (creature.tribe == line) {
            ++copies;
            CHECK(evo::newcomer_text("Big Bob-2", creature) == first->text);
        }
    CHECK(copies == evo::newcomer_count);
    const auto again = evo::kept_creature(application);
    REQUIRE(again);
    CHECK(again->file_name == first->file_name);
    CHECK(again->text == first->text);
    application.rename_selected("Ann");
    CHECK(evo::kept_creature(application)->text.starts_with("Ann EVO"));
    application.rename_selected("");
    CHECK_MESSAGE(application.selected_name() == "Big Bob-2",
                  "without a name of its own it carries the line's");
}

TEST_CASE("a stored world that cannot be opened, or a store that cannot be listed, never stops SEND (#615)") {
    const auto release = stored(evo::stored_open_world());
    auto own = evo::stored_open_world();
    for (int tick = 0; tick < 5; ++tick)
        own.tick();
    evo::Application ended(7, line_founders(), short_line());
    run_out(ended);
    const auto text = evo::leaving_text(ended);
    REQUIRE(text);
    const auto arrives = [&](const FailingStore &store) {
        evo::Application application(7, line_founders(), short_line());
        const auto walked = evo::walk_in(application, *text, &store);
        CHECK(walked.refused.empty());
        REQUIRE(application.world().arrivals()[0]);
        CHECK(application.world().arrivals()[0]->name == ended.line_name());
        return walked.entry;
    };

    FailingStore store(true);
    const auto older = evo::saves::save_world(store, own, "20261224-120000");
    const auto newer = evo::saves::save_world(store, evo::stored_open_world(), "20261225-120000");
    REQUIRE(evo::open_world_destination(&store).entry == newer);
    store.closed = {newer};
    CHECK_THROWS_AS(static_cast<void>(store.read(newer)), std::runtime_error);
    auto found = evo::open_world_destination(&store);
    CHECK(found.entry == older);
    CHECK(stored(found.world) == stored(own));
    CHECK(arrives(store) == older);
    store.closed = {newer, older};
    found = evo::open_world_destination(&store);
    CHECK(found.entry.empty());
    CHECK(stored(found.world) == release);
    CHECK(found.hunter);
    CHECK(arrives(store).empty());

    const FailingStore unlisted(false);
    CHECK_THROWS_AS(static_cast<void>(unlisted.entries()), std::runtime_error);
    CHECK(stored(evo::open_world_destination(&unlisted).world) == release);
    CHECK(arrives(unlisted).empty());
}

namespace {
constexpr std::string_view stamp = "20261226-120000";

evo::WorldSettings every_layer() {
    evo::WorldSettings rules;
    rules.ground.mode = evo::GroundMode::on;
    rules.climate.seasons = rules.carcasses.on = rules.growth.on = true;
    return rules;
}

evo::World layered(int ticks) {
    const auto open = evo::testing::stores::restored(stored(evo::stored_open_world()), every_layer());
    auto world = evo::testing::with_last_days(
        open,
        {{0, evo::Cause::starved}, {3, evo::Cause::aged}, {open.creatures().size() - 1, evo::Cause::aged}});
    evo::testing::run(world, ticks);
    return world;
}

std::vector<std::uint32_t> ids_of(std::span<const evo::Carcass> bodies) {
    std::vector<std::uint32_t> ids;
    for (const auto &body : bodies)
        ids.push_back(body.id);
    return ids;
}
}

TEST_CASE("SEND into a world of your own with every layer finds its soil and bodies there, and RESTART "
          "brings them back (#615, #632, #637)") {
    const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
    const auto own = layered(90);
    REQUIRE(own.carcasses());
    REQUIRE(own.carcasses()->lying().size() >= 3);
    REQUIRE_FALSE(own.ground()->state().cells.empty());
    kinetra_lab::MemoryStore store;
    evo::saves::save_world(store, own, std::string(stamp));
    auto expected = evo::testing::stores::restored(stored(own), {});
    expected.admit_line(evo::read_newcomer(text).founder, "Yara");
    const auto began = stored(expected);
    const auto lying = ids_of(expected.carcasses()->lying());

    evo::Application application(evo::testing::with_every_death(true));
    run(application, 2);
    REQUIRE_FALSE(application.bodies().empty());
    REQUIRE(evo::walk_in(application, text, &store).refused.empty());
    CHECK(stored(application.world()) == began);
    CHECK(ids_of(application.bodies()) == lying);
    std::size_t walked_in = 0;
    for (const auto &creature : application.world().creatures())
        if (creature.tribe == evo::first_newcomer_tribe) {
            ++walked_in;
            CHECK(evo::shown_size(creature, application.world().settings()) == creature.body.size);
        }
    CHECK(walked_in == evo::newcomer_count);
    run(application, 60);
    evo::testing::run(expected, 60);
    REQUIRE(application.world().ticks() == expected.ticks());
    CHECK(stored(application.world()) == stored(expected));
    application.restart();
    CHECK(stored(application.world()) == began);
    CHECK(ids_of(application.bodies()) == lying);
}

TEST_CASE("a SEND that is refused leaves the run its bodies and its chronicle (#615, #637)") {
    for (const bool carcasses : {false, true}) {
        CAPTURE(carcasses);
        evo::Application application(evo::testing::with_every_death(carcasses));
        application.follow(application.world().creatures()[0].id);
        application.rename_selected("Tom");
        run(application, 2);
        const auto bodies = ids_of(application.bodies());
        REQUIRE_FALSE(bodies.empty());
        REQUIRE(application.births_deaths().told().size() == 1);
        const auto before = stored(application.world());
        kinetra_lab::MemoryStore store;
        evo::saves::save_world(store, visited(4), std::string(stamp));
        const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
        CHECK_FALSE(evo::walk_in(application, text, &store).refused.empty());
        CHECK(stored(application.world()) == before);
        CHECK(ids_of(application.bodies()) == bodies);
        REQUIRE(application.births_deaths().told().size() == 1);
        CHECK(application.births_deaths().told()[0].name == "Tom");
    }
}

TEST_CASE("a name you gave in a run does not go along with SEND to the creature with that number, whose "
          "death the chronicle leaves out (#615, #637)") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    const evo::World fresh(settings, 7, line_founders());
    const auto number = fresh.creatures()[0].id;
    kinetra_lab::MemoryStore store;
    evo::saves::save_world(store, evo::testing::with_last_days(fresh, {{0, evo::Cause::aged}}),
                           std::string(stamp));
    evo::Application application(evo::World(evo::testing::calm(2, 2), 3, line_founders()));
    REQUIRE(application.world().creatures()[0].id == number);
    application.follow(number);
    application.rename_selected("Tom");
    const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
    REQUIRE(evo::walk_in(application, text, &store).refused.empty());
    REQUIRE(application.world().creatures()[0].id == number);
    CHECK(application.name_of(number).empty());
    run(application, 2);
    CHECK(std::ranges::count(application.bodies(), number, &evo::Carcass::id) == 1);
    CHECK(application.births_deaths().told().empty());
}

TEST_CASE("a child that is still small is kept whole: let in from its file it is as large as the grown "
          "(#615, #637)") {
    auto settings = evo::testing::calm(1, 30);
    settings.growth.on = true;
    evo::Application application(evo::testing::with_a_birth(settings));
    run(application, 2);
    REQUIRE(application.world().creatures().size() == 2);
    const auto child = application.world().creatures()[1];
    REQUIRE(evo::shown_size(child, settings) < 0.6f * child.body.size);
    application.follow(child.id);
    const auto kept = evo::kept_creature(application);
    REQUIRE(kept);
    REQUIRE(evo::let_in(application, kept->text).empty());
    const auto creatures = application.world().creatures();
    REQUIRE(creatures.size() == 2 + evo::newcomer_count);
    for (const auto &walked_in : creatures.subspan(2)) {
        CHECK(walked_in.body == child.body);
        CHECK(evo::shown_size(walked_in, settings) == child.body.size);
    }
    run(application, 2);
    CHECK(application.births_deaths().told().empty());
}
