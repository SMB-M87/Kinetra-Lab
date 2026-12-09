#include "evo/observatory.h"
#include "evo/open_world.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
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
evo::World observed(const std::filesystem::path &directory, double seconds) {
    auto world = evo::stored_open_world();
    evo::Observatory observatory(directory, world, schools);
    const double end = world.seconds() + seconds;
    while (world.seconds() < end) {
        world.tick();
        observatory.observe(world);
    }
    observatory.close(world);
    return world;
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

TEST_CASE("an observatory refuses a directory it cannot write") {
    const auto directory = empty_directory("blocked");
    std::filesystem::create_directories(directory);
    const auto file = directory / "file";
    std::ofstream(file) << "not a directory";
    const auto world = evo::stored_open_world();
    CHECK_THROWS_AS(evo::Observatory(file / "inside", world, schools), std::runtime_error);
    std::filesystem::remove_all(directory);
}
