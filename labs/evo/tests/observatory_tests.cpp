#include "evo/observatory.h"
#include "evo/open_world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>
#include <kinetra/testing/failure_artifacts.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::array<std::string_view, 4> schools{"meadow", "maze", "rift", "open"};

/// A directory of its own for `name` under the system's temporary directory, empty.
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

/// The lines of `lines` that hold `part`.
std::size_t holding(const std::vector<std::string> &lines, std::string_view part) {
    return static_cast<std::size_t>(std::ranges::count_if(
        lines, [&](const std::string &line) { return line.find(part) != std::string::npos; }));
}

/// The whole number after `"key":` in `line`.
std::uint64_t field(const std::string &line, std::string_view key) {
    const auto at = line.find("\"" + std::string(key) + "\":");
    REQUIRE(at != std::string::npos);
    return std::stoull(line.substr(at + key.size() + 3));
}

/// The stored open world, observed in `directory` for `seconds` simulated seconds.
evo::World observed(const std::filesystem::path &directory, double seconds, kinetra::Log *log = nullptr) {
    auto world = evo::stored_open_world();
    evo::Observatory observatory(directory, world, schools, log);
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

/// The number that follows `prefix` in `line`.
double real_after(const std::string &line, std::string_view prefix) {
    const auto at = line.find(prefix);
    REQUIRE(at != std::string::npos);
    return std::stod(line.substr(at + prefix.size()));
}

} // namespace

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
    // Every id of the living has a line that brought it in.
    for (const auto &creature : world.creatures())
        CHECK(holding(lineage, "\"id\":" + std::to_string(creature.id) + ",\"parent\"") == 1);

    // The chronicle from the start on, and none of the stored world's past.
    const auto events = lines_of(directory / "events.jsonl");
    CHECK(events.size() == world.chronicle().size() - before.chronicle().size());
    CHECK(!events.empty());

    // One observation after a minute and one at the end, each with a line per tribe that has
    // lived and per camp.
    const auto tribes = lines_of(directory / "tribes.jsonl");
    CHECK(tribes.size() == 2 * schools.size());
    std::uint64_t living = 0;
    for (std::size_t index = schools.size(); index < tribes.size(); ++index)
        living += field(tribes[index], "living");
    CHECK(living == world.creatures().size());
    CHECK(field(tribes.back(), "tick") == world.ticks());
    // A tribe's `eaten` at the end is what its living ate and what those that died while it was
    // watched ate; the stored world's genes are today's, so sizes do not spread and a reflex
    // brain's time constant is one decision (#644).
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
    // A world of pieces keeps no ledger and names no ecology, as before #653.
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
    // The world it watched is the one that runs without it.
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
    // The seed is the stored world's, known before either run, so a run that throws still
    // leaves it in the evidence.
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
    // One info record per line of events.jsonl, at the event's own tick, its kind the message.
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

TEST_CASE("an observatory refuses a directory it cannot write") {
    const auto directory = empty_directory("blocked");
    std::filesystem::create_directories(directory);
    const auto file = directory / "file";
    std::ofstream(file) << "not a directory";
    const auto world = evo::stored_open_world();
    CHECK_THROWS_AS(evo::Observatory(file / "inside", world, schools), std::runtime_error);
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
        evo::Observatory observatory(directory, world, schools);
        while (world.seconds() < 130) {
            world.tick();
            observatory.observe(world);
        }
        observatory.close(world);
    }
    const auto run = lines_of(directory / "run.json");
    REQUIRE(run.size() == 1);
    CHECK(run[0].find("\"ecology\":\"flow\"") != std::string::npos);
    // After the first and second minute, and at the close.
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
        // A minute of night took no light: its grazers' efficiency is null.
        if (real_after(line, "\"flows\":{\"light\":") == 0)
            CHECK(line.find("\"efficiency\":{\"grazers\":null") != std::string::npos);
        else
            CHECK(
                real_after(line, "\"efficiency\":{\"grazers\":") ==
                doctest::Approx(real_after(line, "\"eaten\":") / real_after(line, "\"flows\":{\"light\":")));
    }
    // The flows of the lines add up to what flowed since the observatory opened.
    const auto flowed = evo::flows_between(start, ledger);
    CHECK(flowed.light > 0);
    CHECK(light == doctest::Approx(flowed.light).epsilon(1e-12));
    CHECK(eaten == doctest::Approx(flowed.intake[0]).epsilon(1e-12));
    CHECK(caught == doctest::Approx(flowed.intake[1]).epsilon(1e-12));
    CHECK(field(lines.back(), "tick") == world.ticks());
    std::filesystem::remove_all(directory);
}
