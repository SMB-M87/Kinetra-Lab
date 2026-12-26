#include "evo/application.h"
#include "evo/destination.h"
#include "evo/newcomer.h"
#include "evo/observatory.h"
#include "evo/open_world.h"
#include "evo/saves.h"

#include "test_worlds.h"

#include <doctest/doctest.h>
#include <kinetra/testing/failure_artifacts.h>
#include <kinetra_lab/storage.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::array<std::string_view, 4> schools{"meadow", "maze", "rift", "open"};

std::filesystem::path empty_directory(std::string_view name) {
    const auto directory =
        std::filesystem::temp_directory_path() / ("kinetra_evo_observatory_" + std::string(name));
    std::filesystem::remove_all(directory);
    return directory;
}

std::vector<std::string> lines_of(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    REQUIRE(file);
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
        lines.push_back(line);
    return lines;
}

std::string text_of(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

std::size_t holding(const std::vector<std::string> &lines, std::string_view part) {
    return static_cast<std::size_t>(std::ranges::count_if(
        lines, [&](const std::string &line) { return line.find(part) != std::string::npos; }));
}

std::uint64_t field(const std::string &line, std::string_view key) {
    const auto at = line.find("\"" + std::string(key) + "\":");
    REQUIRE(at != std::string::npos);
    return std::stoull(line.substr(at + key.size() + 3));
}

evo::World observed(const std::filesystem::path &directory, double seconds, kinetra::Log *log = nullptr) {
    auto world = evo::stored_open_world();
    evo::saves::ObservationFolder folder(directory);
    evo::Observatory observatory(folder, world, schools, log);
    const double end = world.seconds() + seconds;
    while (world.seconds() < end) {
        if (log)
            log->set_time({world.ticks(), 0});
        world.tick();
        observatory.observe(world);
    }
    observatory.close(world);
    return world;
}

double real_after(const std::string &line, std::string_view prefix) {
    const auto at = line.find(prefix);
    REQUIRE(at != std::string::npos);
    return std::stod(line.substr(at + prefix.size()));
}

class MemorySink final : public evo::ObservationSink {
  public:
    void open(std::string_view file) override {
        opened.emplace_back(file);
        texts[std::string(file)];
    }
    void line(std::string_view file, std::string_view text) override {
        const auto found = texts.find(std::string(file));
        REQUIRE(found != texts.end());
        found->second.append(text).push_back('\n');
    }
    void flush() override { ++flushes; }
    void close() override { ++closes; }

    std::vector<std::string> opened;
    std::map<std::string, std::string> texts;
    int flushes{}, closes{};
};

}

TEST_CASE("an observatory hands its lines to its sink, which a folder writes as files byte for byte (#475)") {
    const auto directory = empty_directory("sink");
    auto world = evo::stored_open_world();
    auto copy = world;
    MemorySink memory;
    {
        evo::saves::ObservationFolder folder(directory);
        evo::Observatory to_files(folder, world, schools);
        evo::Observatory to_memory(memory, copy, schools);
        const double end = world.seconds() + 130;
        while (world.seconds() < end) {
            world.tick();
            copy.tick();
            to_files.observe(world);
            to_memory.observe(copy);
        }
        to_files.close(world);
        to_memory.close(copy);
    }
    CHECK(memory.opened == std::vector<std::string>{"run.json", "tribes.jsonl", "camps.jsonl", "events.jsonl",
                                                    "lineage.jsonl", "trips.jsonl"});
    CHECK(memory.closes == 1);
    CHECK(memory.flushes >= 3);
    std::size_t files = 0;
    for (const auto &entry : std::filesystem::directory_iterator(directory)) {
        ++files;
        const auto name = entry.path().filename().string();
        REQUIRE(memory.texts.contains(name));
        CHECK(text_of(entry.path()) == memory.texts.at(name));
    }
    CHECK(files == memory.texts.size());
    CHECK_FALSE(memory.texts.at("tribes.jsonl").empty());
    std::filesystem::remove_all(directory);
}

TEST_CASE("an observatory writes every birth, death and event, and the tribes and camps once a minute") {
    const auto directory = empty_directory("account");
    const auto before = evo::stored_open_world();
    const auto world = observed(directory, 70);
    const auto &tally = world.tally(), &was = before.tally();

    const auto lineage = lines_of(directory / "lineage.jsonl");
    CHECK(holding(lineage, "\"event\":\"present\"") == before.creatures().size());
    CHECK(holding(lineage, "\"event\":\"born\"") == tally.births - was.births);
    CHECK(holding(lineage, "\"event\":\"founded\"") == tally.rescued - was.rescued);
    CHECK(holding(lineage, "\"cause\":\"starved\"") == tally.starved - was.starved);
    CHECK(holding(lineage, "\"cause\":\"aged\"") == tally.aged - was.aged);
    CHECK(holding(lineage, "\"cause\":\"caught\"") == tally.caught - was.caught);
    CHECK(tally.births > was.births);
    CHECK(tally.starved + tally.aged > was.starved + was.aged);
    for (const auto &creature : world.creatures())
        CHECK(holding(lineage, "\"id\":" + std::to_string(creature.id) + ",\"parent\"") == 1);

    const auto events = lines_of(directory / "events.jsonl");
    CHECK(events.size() == world.chronicle().size() - before.chronicle().size());
    CHECK(!events.empty());

    const auto tribes = lines_of(directory / "tribes.jsonl");
    CHECK(tribes.size() == 2 * schools.size());
    std::uint64_t living = 0;
    for (std::size_t index = schools.size(); index < tribes.size(); ++index)
        living += field(tribes[index], "living");
    CHECK(living == world.creatures().size());
    CHECK(field(tribes.back(), "tick") == world.ticks());
    std::uint64_t eaten = 0, eaten_by_living = 0, eaten_by_dead = 0;
    for (std::size_t index = schools.size(); index < tribes.size(); ++index) {
        eaten += field(tribes[index], "eaten");
        CHECK(tribes[index].find("\"size\":1,\"size_spread\":0,\"elongation\":1,") != std::string::npos);
        CHECK(tribes[index].find("\"time_constant\":1,") != std::string::npos);
    }
    for (const auto &creature : world.creatures())
        eaten_by_living += creature.eaten;
    for (const auto &line : lineage)
        if (line.find("\"event\":\"died\"") != std::string::npos)
            eaten_by_dead += field(line, "eaten");
    CHECK(eaten == eaten_by_living + eaten_by_dead);
    const auto camps = lines_of(directory / "camps.jsonl");
    CHECK(holding(camps, "\"tick\":" + std::to_string(world.ticks()) + ",") == world.camps().size());

    for (const auto &file : {"run.json", "tribes.jsonl", "camps.jsonl", "events.jsonl", "lineage.jsonl"})
        for (const auto &line : lines_of(directory / file)) {
            CAPTURE(line);
            CHECK(line.starts_with('{'));
            CHECK(line.ends_with('}'));
        }
    const auto run = lines_of(directory / "run.json");
    REQUIRE(run.size() == 1);
    CHECK(run[0].find("\"seed\":4,\"habitat\":\"open\",\"settling\":true") != std::string::npos);
    CHECK(run[0].find("\"tribes\":[\"meadow\",\"maze\",\"rift\",\"open\"]") != std::string::npos);
    CHECK(run[0].find("\"diligence_drift\":0.05,\"body_drift\":0,") != std::string::npos);
    CHECK(run[0].find("ecology") == std::string::npos);
    CHECK_FALSE(std::filesystem::exists(directory / "ledger.jsonl"));
    std::filesystem::remove_all(directory);
}

TEST_CASE("an observatory writes the same files for the same world, and leaves the world as it was") {
    const auto first = empty_directory("first"), second = empty_directory("second");
    const auto one = observed(first, 20), other = observed(second, 20);
    for (const auto &file : {"run.json", "tribes.jsonl", "camps.jsonl", "events.jsonl", "lineage.jsonl"}) {
        CAPTURE(file);
        CHECK(text_of(first / file) == text_of(second / file));
    }
    auto unobserved = evo::stored_open_world();
    while (unobserved.seconds() < one.seconds())
        unobserved.tick();
    std::ostringstream watched, alone;
    one.store(watched);
    unobserved.store(alone);
    CHECK(watched.str() == alone.str());
    std::filesystem::remove_all(first);
    std::filesystem::remove_all(second);
}

TEST_CASE(
    "an observatory with a run log at trace writes the same files and world, and every event to the log") {
    const auto plain = empty_directory("plain"), logged = empty_directory("logged");
    kinetra::Log log(kinetra::LogLevel::trace);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(100000);
    kinetra::testing::FailureArtifacts evidence;
    evidence.log(ring);
    evidence.seed(evo::stored_open_world().seed());
    const auto one = observed(plain, 70), other = observed(logged, 70, &log);
    for (const auto &file : {"run.json", "tribes.jsonl", "camps.jsonl", "events.jsonl", "lineage.jsonl"}) {
        CAPTURE(file);
        CHECK(text_of(plain / file) == text_of(logged / file));
    }
    std::ostringstream without, with;
    one.store(without);
    other.store(with);
    CHECK(without.str() == with.str());
    const auto events = lines_of(logged / "events.jsonl");
    std::vector<const kinetra::LogRecord *> told;
    std::size_t observations = 0;
    for (const auto &record : ring.records()) {
        CHECK(record.category == "evo.observatory");
        if (record.level == kinetra::LogLevel::info)
            told.push_back(&record);
        else if (record.message == "observation")
            ++observations;
    }
    REQUIRE_FALSE(events.empty());
    REQUIRE(told.size() == events.size());
    for (std::size_t i = 0; i < events.size(); ++i) {
        CAPTURE(events[i]);
        CHECK(events[i].starts_with("{\"tick\":" + std::to_string(told[i]->time.tick) + ",\"kind\":\"" +
                                    told[i]->message + "\""));
    }
    CHECK(observations >= 1);
    std::filesystem::remove_all(plain);
    std::filesystem::remove_all(logged);
}

TEST_CASE("an observatory writes the ground under each tribe and leaves a layered world as it was (#632)") {
    std::istringstream in{std::string(evo::stored_open_world_text())};
    evo::WorldSettings rules;
    rules.ground.mode = evo::GroundMode::on;
    auto world = evo::World::restored(in, rules);
    auto unobserved = world;
    MemorySink sink;
    evo::Observatory observatory(sink, world, schools);
    for (int tick = 0; tick < 130 * 60; ++tick) {
        world.tick();
        unobserved.tick();
        observatory.observe(world);
    }
    observatory.close(world);
    CHECK(evo::testing::stored(world) == evo::testing::stored(unobserved));

    CHECK(sink.texts["run.json"].find("\"ground\":{\"mode\":\"on\",\"cell\":8,\"balance\":1,") !=
          std::string::npos);
    std::vector<std::string> tribes, worlds;
    std::istringstream lines(sink.texts["ground.jsonl"]);
    for (std::string line; std::getline(lines, line);)
        (line.find("\"of\":\"tribe\"") != std::string::npos ? tribes : worlds).push_back(line);
    REQUIRE(worlds.size() == 3);
    CHECK(tribes.size() == 3 * schools.size());
    const auto survey = world.ground()->survey();
    REQUIRE(survey.worn > 0);
    CHECK(field(worlds.back(), "tick") == world.ticks());
    CHECK(field(worlds.back(), "worn") == survey.worn);
    CHECK(field(worlds.back(), "barren") == world.ground()->state().barren);
    CHECK(real_after(worlds.back(), "\"poorest_changed\":") == doctest::Approx(survey.poorest_changed));
    for (const auto &line : tribes) {
        CAPTURE(line);
        const auto tribe = field(line, "tribe");
        double sum = 0;
        std::size_t living = 0;
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::grazer && creature.tribe == tribe) {
                sum += static_cast<double>(world.ground()->richness(creature.position));
                ++living;
            }
        if (field(line, "tick") != world.ticks())
            continue;
        if (living == 0)
            CHECK(line.find("\"grazers\":null") != std::string::npos);
        else
            CHECK(real_after(line, "\"grazers\":") ==
                  doctest::Approx(sum / static_cast<double>(living)).epsilon(1e-6));
    }

    MemorySink plain;
    const evo::Observatory without(plain, evo::stored_open_world(), schools);
    CHECK_FALSE(plain.texts.contains("ground.jsonl"));
    CHECK(plain.texts["run.json"].find("ground") == std::string::npos);
}

TEST_CASE("an observatory refuses a directory it cannot write") {
    const auto directory = empty_directory("blocked");
    std::filesystem::create_directories(directory);
    const auto file = directory / "file";
    std::ofstream(file) << "not a directory";
    const auto world = evo::stored_open_world();
    CHECK_THROWS_AS(evo::saves::ObservationFolder{file / "inside"}, std::runtime_error);
    std::filesystem::remove_all(directory);
}

TEST_CASE("under flow an observatory writes the ledger once a minute: stocks, flows and efficiency (#653)") {
    const auto directory = empty_directory("ledger");
    evo::WorldSettings settings;
    settings.ecology = evo::Ecology::flow;
    settings.hunters = 4;
    std::mt19937 random(2);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                             {evo::Brain::random(random, 0.6f), 1, evo::Role::hunter}};
    evo::World world(settings, 2, founders);
    const auto start = world.plants()->ledger();
    {
        evo::saves::ObservationFolder folder(directory);
        evo::Observatory observatory(folder, world, schools);
        while (world.seconds() < 130) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
    }
    const auto run = lines_of(directory / "run.json");
    REQUIRE(run.size() == 1);
    CHECK(run[0].find("\"ecology\":\"flow\"") != std::string::npos);
    const auto lines = lines_of(directory / "ledger.jsonl");
    REQUIRE(lines.size() == 3);
    const auto &ledger = world.plants()->ledger();
    double light = 0, eaten = 0, caught = 0;
    for (const auto &line : lines) {
        CAPTURE(line);
        CHECK(line.starts_with("{\"tick\":"));
        CHECK(line.find("\"stocks\":{\"plants\":") != std::string::npos);
        CHECK(line.find("\"grains\":{\"soil\":") != std::string::npos);
        CHECK(line.find("\"efficiency\":{\"grazers\":") != std::string::npos);
        light += real_after(line, "\"flows\":{\"light\":");
        eaten += real_after(line, "\"eaten\":");
        caught += real_after(line, "\"caught\":");
        if (real_after(line, "\"flows\":{\"light\":") == 0)
            CHECK(line.find("\"efficiency\":{\"grazers\":null") != std::string::npos);
        else
            CHECK(
                real_after(line, "\"efficiency\":{\"grazers\":") ==
                doctest::Approx(real_after(line, "\"eaten\":") / real_after(line, "\"flows\":{\"light\":")));
    }
    const auto flowed = evo::flows_between(start, ledger);
    CHECK(flowed.light > 0);
    CHECK(light == doctest::Approx(flowed.light).epsilon(1e-12));
    CHECK(eaten == doctest::Approx(flowed.intake[0]).epsilon(1e-12));
    CHECK(caught == doctest::Approx(flowed.intake[1]).epsilon(1e-12));
    CHECK(field(lines.back(), "tick") == world.ticks());
    std::filesystem::remove_all(directory);
}

namespace {

class CallSink final : public evo::ObservationSink {
  public:
    void open(std::string_view file) override { calls.push_back("open " + std::string(file)); }
    void line(std::string_view file, std::string_view) override {
        calls.push_back("line " + std::string(file));
    }
    void flush() override { calls.emplace_back("flush"); }
    void close() override { calls.emplace_back("close"); }
    void mark() { calls.emplace_back("tick"); }

    std::vector<std::string> calls;
};

evo::World flowing_world() {
    evo::WorldSettings settings;
    settings.ecology = evo::Ecology::flow;
    settings.hunters = 4;
    std::mt19937 random(2);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                             {evo::Brain::random(random, 0.6f), 1, evo::Role::hunter}};
    return {settings, 2, founders};
}

std::string refusal(const std::function<void()> &action) {
    try {
        action();
    } catch (const std::runtime_error &error) {
        return error.what();
    }
    return {};
}

}

TEST_CASE("an observatory opens every file before its first line, the ledger last, and closes its sink once "
          "(#475)") {
    auto world = flowing_world();
    CallSink sink;
    evo::Observatory observatory(sink, world, schools);
    while (world.seconds() < 130) {
        world.tick();
        sink.mark();
        observatory.observe(world);
    }
    observatory.close(world);

    const std::vector<std::string> opens{"open run.json",     "open tribes.jsonl",  "open camps.jsonl",
                                         "open events.jsonl", "open lineage.jsonl", "open trips.jsonl",
                                         "open ledger.jsonl"};
    REQUIRE(sink.calls.size() > opens.size());
    CHECK(std::vector<std::string>(sink.calls.begin(), sink.calls.begin() + 7) == opens);
    CHECK(std::ranges::count_if(sink.calls,
                                [](const std::string &call) { return call.starts_with("open "); }) == 7);
    for (const auto &call : sink.calls)
        if (call.starts_with("line "))
            CHECK(std::ranges::find(opens, "open " + call.substr(5)) != opens.end());
    CHECK(sink.calls[7] == "line run.json");
    CHECK(sink.calls[8] == "flush");
    CHECK(sink.calls.back() == "close");
    CHECK(std::ranges::count(sink.calls, std::string("close")) == 1);
    CHECK(std::ranges::count(sink.calls, std::string("line ledger.jsonl")) >= 2);
}

TEST_CASE("an observatory flushes its sink after each observation, before the world moves on (#475)") {
    auto world = evo::stored_open_world();
    CallSink sink;
    evo::Observatory observatory(sink, world, schools);
    const double end = world.seconds() + 130;
    while (world.seconds() < end) {
        world.tick();
        sink.mark();
        observatory.observe(world);
    }
    std::size_t observed = 0;
    for (std::size_t index = 0; index < sink.calls.size(); ++index) {
        if (sink.calls[index] != "line tribes.jsonl" ||
            (index + 1 < sink.calls.size() && sink.calls[index + 1] == "line tribes.jsonl"))
            continue;
        ++observed;
        bool flushed = false;
        for (auto next = index + 1; next < sink.calls.size() && sink.calls[next] != "tick"; ++next)
            flushed = flushed || sink.calls[next] == "flush";
        CHECK(flushed);
    }
    CHECK(observed >= 2);
    CHECK(observed == observatory.observations());
}

TEST_CASE(
    "an observation folder keeps the observatory's messages: the folder it cannot make, the file it cannot "
    "open (#475)") {
    const auto directory = empty_directory("messages");
    std::filesystem::create_directories(directory);
    std::ofstream(directory / "file") << "not a directory";
    const auto inside = directory / "file" / "inside";
    CHECK(refusal([&] {
              evo::saves::ObservationFolder{inside};
          }).starts_with("Cannot make " + inside.string() + ": "));

    std::filesystem::create_directories(directory / "taken" / "events.jsonl");
    const auto world = evo::stored_open_world();
    {
        evo::saves::ObservationFolder folder(directory / "taken");
        CHECK(refusal([&] { evo::Observatory{folder, world, schools}; }) ==
              "Cannot write " + (directory / "taken" / "events.jsonl").string());
    }
    std::filesystem::remove_all(directory);
}

TEST_CASE("an observation folder reports a line the disk refused when it closes (#475)") {
    if (!std::filesystem::exists("/dev/full"))
        return;
    const auto directory = empty_directory("full");
    std::filesystem::create_directories(directory);
    std::filesystem::create_symlink("/dev/full", directory / "lineage.jsonl");
    auto world = evo::stored_open_world();
    evo::saves::ObservationFolder folder(directory);
    evo::Observatory observatory(folder, world, schools);
    world.tick();
    observatory.observe(world);
    CHECK(refusal([&] { observatory.close(world); }) ==
          "Cannot write the observatory in " + directory.string());
    std::filesystem::remove_all(directory);
}

namespace {

const std::vector<std::string> observed_files{"run.json",     "tribes.jsonl",  "camps.jsonl",
                                              "events.jsonl", "lineage.jsonl", "trips.jsonl"};

void play(evo::Application &application, int ticks, const std::function<void()> &after = {}) {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    for (int tick = 0; tick < ticks; ++tick) {
        application.advance(1.0 / 60, {}, camera);
        if (after)
            after();
    }
}

std::unique_ptr<evo::Application> meadow_run(std::uint32_t seed = 2) {
    std::mt19937 random(2);
    return std::make_unique<evo::Application>(
        seed, std::vector<evo::Founder>{{evo::Brain::random(random, 0.6f), 0}}, evo::WorldSettings{});
}

}

TEST_CASE("a changed rule and its way back write a line each, from the tick they count, and an unchanged "
          "world none (#1203)") {
    std::mt19937 random(2);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0}};
    evo::WorldSettings settings;
    settings.night.on = true;
    settings.hunter_rescue_below = 0;
    evo::World world(settings, 3, founders);
    MemorySink sink;
    evo::Observatory observatory(sink, world, schools);
    const auto tick = [&] {
        world.tick();
        observatory.observe(world);
    };
    tick();
    CHECK(sink.texts["events.jsonl"].empty());
    CHECK(sink.texts["run.json"].find("rules") == std::string::npos);
    const auto own = world.rules();
    world.set_rules({.food_share = 1.5f, .mutation_chance = own.mutation_chance, .night_hunters = 3});
    tick();
    tick();
    const std::string changed =
        "{\"tick\":2,\"kind\":\"rule_changed\",\"rule\":\"food\",\"value\":1.5,\"own\":1}\n"
        "{\"tick\":2,\"kind\":\"rule_changed\",\"rule\":\"hunters\",\"value\":3,\"own\":\"auto\"}\n";
    CHECK(sink.texts["events.jsonl"] == changed);

    MemorySink later;
    const evo::Observatory joined(later, world, schools);
    CHECK(later.texts["run.json"].find(",\"rules\":{\"food\":1.5,\"hunters\":3}}") != std::string::npos);

    world.set_rules(own);
    tick();
    CHECK(sink.texts["events.jsonl"] ==
          changed + "{\"tick\":4,\"kind\":\"rule_changed\",\"rule\":\"food\",\"value\":1,\"own\":1}\n"
                    "{\"tick\":4,\"kind\":\"rule_changed\",\"rule\":\"hunters\",\"value\":\"auto\",\"own\":"
                    "\"auto\"}\n");
}

TEST_CASE("an application's run is observed after every tick, byte for byte as the run without one (#1203)") {
    const auto directory = empty_directory("application");
    const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
    auto application = meadow_run();
    auto copy = application->world();
    application->watch(observed);
    application->change_rule(evo::LiveRule::speed, 4);
    MemorySink memory;
    evo::Observatory observatory(memory, copy, schools);
    play(*application, 16 * 60 + 7);
    while (copy.ticks() < application->world().ticks()) {
        copy.tick();
        observatory.observe(copy);
    }
    CHECK(copy.seconds() > 60);
    application.reset();
    observatory.close(copy);
    REQUIRE(observed->ended().size() == 1);
    CHECK(observed->ended()[0].folder == directory);
    CHECK(observed->ended()[0].observations == observatory.observations());
    CHECK(observatory.observations() == 2);
    for (const auto &file : observed_files) {
        CAPTURE(file);
        CHECK(text_of(directory / file) == memory.texts[file]);
    }
    std::filesystem::remove_all(directory);
}

TEST_CASE("another program reads whole lines, up to the last tick, while the run goes on (#1203)") {
    const auto directory = empty_directory("reading");
    const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
    auto application = meadow_run();
    auto copy = application->world();
    application->watch(observed);
    MemorySink memory;
    evo::Observatory observatory(memory, copy, schools);
    std::size_t grew = 0, before = 0;
    play(*application, 1200, [&] {
        copy.tick();
        observatory.observe(copy);
        const auto text = text_of(directory / "lineage.jsonl");
        CHECK(text.ends_with("}\n"));
        CHECK(text == memory.texts["lineage.jsonl"]);
        grew += text.size() > before;
        before = text.size();
    });
    CHECK(grew > 5);
    CHECK(text_of(directory / "run.json") == memory.texts["run.json"]);
    application.reset();
    std::filesystem::remove_all(directory);
}

TEST_CASE("RESTART ends one observation and begins the next in a folder of its own (#1203)") {
    const auto directory = empty_directory("restart");
    const auto second = empty_directory("restart-2"), third = empty_directory("restart-3");
    const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory / "", schools);
    auto application = meadow_run(7);
    application->watch(observed);
    play(*application, 90);
    application->change_rule(evo::LiveRule::food, 2);
    play(*application, 10);
    const auto first_lineage = text_of(directory / "lineage.jsonl");
    application->restart();
    CHECK(text_of(directory / "lineage.jsonl") == first_lineage);
    const auto last = lines_of(directory / "tribes.jsonl");
    REQUIRE_FALSE(last.empty());
    CHECK(field(last.back(), "tick") == 100);
    CHECK(holding(lines_of(directory / "events.jsonl"), "rule_changed") == 1);

    CHECK(field(lines_of(second / "run.json").at(0), "seed") == 8);
    CHECK(holding(lines_of(second / "run.json"), "\"rules\":{\"food\":2}") == 1);
    play(*application, 30);
    CHECK(text_of(directory / "lineage.jsonl") == first_lineage);
    CHECK(text_of(second / "events.jsonl").empty());
    application->restart();
    application.reset();
    REQUIRE(observed->ended().size() == 3);
    CHECK(observed->ended()[1].folder == second);
    CHECK(observed->ended()[2].folder == third);
    CHECK(field(lines_of(second / "tribes.jsonl").back(), "tick") == 30);
    CHECK(field(lines_of(third / "tribes.jsonl").back(), "tick") == 0);
    for (const auto &folder : {directory, second, third})
        std::filesystem::remove_all(folder);
}

TEST_CASE("a run that cannot be observed says so: at once at the start, and after an end that could not be "
          "written (#1203)") {
    const auto directory = empty_directory("refused");
    std::ofstream(directory) << "not a directory";
    {
        const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
        CHECK(refusal([&] { meadow_run()->watch(observed); }).starts_with("Cannot make "));
    }
    std::filesystem::remove_all(directory);
    if (!std::filesystem::exists("/dev/full"))
        return;
    std::filesystem::create_directories(directory);
    std::filesystem::create_symlink("/dev/full", directory / "lineage.jsonl");
    const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
    auto application = meadow_run();
    application->watch(observed);
    play(*application, 5);
    application.reset();
    CHECK(refusal([&] { (void)observed->ended(); }).starts_with("Cannot write the observatory in "));
    std::filesystem::remove_all(directory);
}

TEST_CASE("a RESTART that cannot be observed changes nothing, and the run goes on (#1203)") {
    struct Refusing final : evo::WorldWatcher {
        void begin(const evo::World &) override {}
        void tick(const evo::World &) override { ++ticks; }
        void restart(const evo::World &, const evo::World &) override {
            if (refuses)
                throw std::runtime_error("no room");
        }
        void end(const evo::World &) noexcept override { ++ends; }
        bool refuses{true};
        int ticks{}, ends{};
    };
    const auto watcher = std::make_shared<Refusing>();
    auto application = meadow_run(7);
    application->watch(watcher);
    application->change_rule(evo::LiveRule::food, 2);
    play(*application, 90);
    application->follow(application->world().creatures().front().id);
    REQUIRE(application->chosen());
    const auto before = application->world().fingerprint();
    const auto seed = application->status();
    CHECK(refusal([&] { application->restart(); }) == "no room");
    CHECK(application->world().fingerprint() == before);
    CHECK(application->status() == seed);
    CHECK(application->chosen());
    CHECK(watcher->ends == 0);
    play(*application, 10);
    CHECK(application->world().ticks() == 100);
    CHECK(watcher->ticks == 100);
    watcher->refuses = false;
    application->restart();
    CHECK(application->world().ticks() == 0);
    CHECK(application->world().seed() == 8);
    CHECK(application->world().rules().food_share == 2);
    CHECK_FALSE(application->chosen());
}

TEST_CASE("a run whose next folder cannot be made is observed to its own end (#1203)") {
    const auto directory = empty_directory(std::string(230, 'r'));
    std::error_code error;
    if (!std::filesystem::create_directories(directory, error) || error)
        return;
    const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
    auto application = meadow_run();
    application->watch(observed);
    play(*application, 5);
    CHECK(refusal([&] { application->restart(); }).starts_with("Cannot make "));
    CHECK(observed->ended().empty());
    play(*application, 25);
    application.reset();
    REQUIRE(observed->ended().size() == 1);
    CHECK(field(lines_of(directory / "tribes.jsonl").back(), "tick") == 30);
    std::filesystem::remove_all(directory);
}

TEST_CASE("RESTART leaves the folders of an earlier program as they are and takes the first free number "
          "(#1203)") {
    const auto directory = empty_directory("numbered");
    const auto second = empty_directory("numbered-2"), third = empty_directory("numbered-3"),
               fourth = empty_directory("numbered-4"), fifth = empty_directory("numbered-5");
    std::filesystem::create_directories(second);
    std::ofstream(second / "run.json") << "measured before";
    std::filesystem::create_directories(fourth);
    const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
    auto application = meadow_run();
    application->watch(observed);
    play(*application, 5);
    application->restart();
    play(*application, 5);
    application->restart();
    application.reset();
    REQUIRE(observed->ended().size() == 3);
    CHECK(observed->ended()[1].folder == third);
    CHECK(observed->ended()[2].folder == fifth);
    CHECK(text_of(second / "run.json") == "measured before");
    CHECK(std::filesystem::is_empty(fourth));
    for (const auto &folder : {directory, second, third, fourth, fifth})
        std::filesystem::remove_all(folder);
}

TEST_CASE("a SEND between worlds of other layers observes each with its own files, and counts the eight as "
          "founded, not born (#615, #632, #637)") {
    const auto directory = empty_directory("send"), second = empty_directory("send-2");
    const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
    auto layers = evo::testing::calm(4, 4);
    layers.ground.mode = evo::GroundMode::on;
    layers.carcasses.on = true;
    evo::WorldSettings rules;
    rules.carcasses = layers.carcasses;
    rules.ground = layers.ground;
    for (const bool run_has_layers : {true, false}) {
        CAPTURE(run_has_layers);
        const auto observed = std::make_shared<evo::saves::ObservedRuns>(directory, schools);
        auto application = std::make_unique<evo::Application>(
            evo::World(run_has_layers ? layers : evo::testing::calm(4, 4), 3,
                       std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}));
        application->watch(observed);
        play(*application, 30);
        kinetra_lab::MemoryStore store;
        evo::saves::save_world(store,
                               evo::testing::stores::restored(evo::testing::stored(evo::stored_open_world()),
                                                              run_has_layers ? evo::WorldSettings{} : rules),
                               "20261226-120000");
        REQUIRE(evo::walk_in(*application, text, &store).refused.empty());
        play(*application, 60);
        application.reset();
        REQUIRE(observed->ended().size() == 2);
        for (const std::string_view file : {"ground.jsonl", "carcasses.jsonl"}) {
            CAPTURE(file);
            CHECK(std::filesystem::exists(directory / file) == run_has_layers);
            CHECK(std::filesystem::exists(second / file) != run_has_layers);
        }
        std::uint64_t counted = 0, listed = 0;
        for (const auto &line : lines_of(second / "tribes.jsonl"))
            if (line.find("\"tribe\":4,") != std::string::npos)
                counted += field(line, "founded");
        for (const auto &line : lines_of(second / "lineage.jsonl"))
            listed += line.find("\"event\":\"founded\"") != std::string::npos &&
                      line.find("\"tribe\":4,") != std::string::npos;
        CHECK(counted == evo::newcomer_count);
        CHECK(listed == evo::newcomer_count);
        std::filesystem::remove_all(directory);
        std::filesystem::remove_all(second);
    }
}
