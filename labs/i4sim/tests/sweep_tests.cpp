// Tests of the sweep: reading a sweep file, the order and filters of its runs, results that do
// not depend on the threads, the summary per mode, the comparison of two sweeps, and the
// recording of a sweep.
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/sweep.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace i4sim;
using namespace i4sim::test;

namespace {
/// A sweep's JSON text with `modes` and `extra` properties, on the test fixture.
std::string sweep_text(const std::string &modes = R"({"improved": {}})", const std::string &extra = "") {
    return R"({"seconds": 1.5, "blueprints": ["test-environment"], "seeds": [1, 2], "modes": )" + modes +
           extra + "}";
}

Sweep parse(const std::string &text) {
    return parse_sweep(text, fixture_blueprint("test-environment").parent_path());
}

/// The message of the std::runtime_error that parsing `text` throws, or "" when it does not.
std::string fault(const std::string &text) {
    try {
        parse(text);
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}

/// Every counter of two runs but the time.
void check_same(const MotionRun &a, const MotionRun &b) {
    CHECK(a.completed == b.completed);
    CHECK(a.contacts == b.contacts);
    CHECK(a.contact_ticks == b.contact_ticks);
    CHECK(a.acceleration_change == b.acceleration_change);
    CHECK(a.waiting_ticks == b.waiting_ticks);
    CHECK(a.stuck_movers == b.stuck_movers);
    CHECK(a.stuck_at_end == b.stuck_at_end);
    CHECK(a.passing_plans == b.passing_plans);
    CHECK(a.passing_cancelled == b.passing_cancelled);
    CHECK(a.passing_contacts == b.passing_contacts);
    CHECK(a.contact_episodes == b.contact_episodes);
    CHECK(a.safety_stops == b.safety_stops);
    CHECK(a.safety_stop_ticks == b.safety_stop_ticks);
    CHECK(a.ticks == b.ticks);
}

std::string runs_csv(const Sweep &sweep, const std::vector<SweepRun> &runs,
                     const std::vector<MotionRun> &results) {
    std::ostringstream out;
    write_sweep_runs(out, sweep, runs, results, "kinetra_i4sim_sweep", "sweep.json");
    return out.str();
}
} // namespace

TEST_CASE("a sweep file is read as written") {
    const auto sweep = parse(R"({
        "description": "Two modes",
        "seconds": 6.17,
        "budgetSeconds": 90.5,
        "blueprints": ["test-environment", "3840x2400", "../blueprints/showcase/corridor-passing.json"],
        "seeds": [7, 0, 4294967295],
        "modes": {
            "zz-first": {"profile": "reciprocal", "pathPlanning": false, "heatMap": false, "recovery": true,
                         "parkingTraffic": true, "junctionTraffic": true, "corridorTraffic": true,
                         "predictivePassing": true, "makeWay": true, "departureCheck": true,
                         "rightOfWay": true, "safetyStop": false, "speed": 300, "force": 2500, "horizon": 0.08,
                         "stepsPerSecond": 400},
            "a_second": {}
        }})");
    CHECK(sweep.description == "Two modes");
    CHECK(sweep.seconds == 6.17);
    CHECK_MESSAGE(sweep_ticks(sweep, sweep.modes[1]) == 1234, "6.17 s at 200 steps per second");
    CHECK_MESSAGE(sweep_ticks(sweep, sweep.modes[0]) == 2468, "and at 400");
    REQUIRE(sweep.budget_seconds);
    CHECK(*sweep.budget_seconds == 90.5);
    REQUIRE(sweep.floors.size() == 3);
    CHECK(sweep.floors[0].path == fixture_blueprint("test-environment"));
    CHECK(sweep.floors[1].path == default_blueprint_directory() / "3840x2400.json");
    CHECK(sweep.floors[2].path.filename() == "corridor-passing.json");
    CHECK(sweep.floors[2].name == "../blueprints/showcase/corridor-passing.json");
    CHECK(sweep.seeds == std::vector<std::uint32_t>{7, 0, 4294967295u});
    // The modes keep the file's order, not the alphabet's.
    REQUIRE(sweep.modes.size() == 2);
    CHECK(sweep.modes[0].name == "zz-first");
    CHECK(sweep.modes[1].name == "a_second");
    const auto &set = sweep.modes[0].settings;
    CHECK(set.profile == SteeringProfile::reciprocal);
    CHECK_FALSE(set.path_planning);
    CHECK_FALSE(set.heatmap);
    CHECK(set.route_recovery);
    CHECK(set.parking_traffic);
    CHECK(set.junction_traffic);
    CHECK(set.corridor_traffic);
    CHECK(set.predictive_passing);
    CHECK(set.make_way);
    CHECK(set.departure_check);
    CHECK(set.right_of_way);
    CHECK_FALSE(set.safety_stop);
    CHECK(set.speed == 300);
    CHECK(set.acceleration_limit == 2500);
    CHECK(set.horizon == 0.08);
    CHECK(set.steps_per_second == 400);
    const MotionSettings defaults;
    const auto &plain = sweep.modes[1].settings;
    CHECK(plain.profile == defaults.profile);
    CHECK(plain.safety_stop == defaults.safety_stop);
    CHECK(plain.speed == defaults.speed);
}

TEST_CASE("an invalid sweep file names its fault") {
    const auto expect = [](const std::string &text, const std::string &part) {
        CAPTURE(text);
        const auto message = fault(text);
        CAPTURE(message);
        CHECK(message.find(part) != std::string::npos);
    };
    expect("[1]", "JSON object");
    expect("{", "Not a JSON sweep");
    expect(sweep_text(R"({"a": {}})", R"(, "seed": 3)"), "Unknown property in the sweep: seed");
    expect(R"({"blueprints": ["test-environment"], "seeds": [1], "modes": {"a": {}}})", "needs seconds");
    expect(R"({"seconds": 0, "blueprints": ["test-environment"], "seeds": [1], "modes": {"a": {}}})",
           "seconds must be a positive number");
    expect(R"({"seconds": "9", "blueprints": ["test-environment"], "seeds": [1], "modes": {"a": {}}})",
           "seconds must be a positive number");
    expect(R"({"seconds": 500001, "blueprints": ["test-environment"], "seeds": [1], "modes": {"a": {}}})",
           "more than 100000000 ticks");
    expect(R"({"seconds": 250001, "blueprints": ["test-environment"], "seeds": [1],
               "modes": {"a": {}, "fine": {"stepsPerSecond": 400}}})",
           "seconds give mode fine more than 100000000 ticks");
    expect(R"({"ticks": 9, "blueprints": ["test-environment"], "seeds": [1], "modes": {"a": {}}})",
           "Unknown property in the sweep: ticks");
    expect(sweep_text(R"({"a": {}})", R"(, "budgetSeconds": 0)"), "budgetSeconds");
    expect(R"({"seconds": 0.045, "blueprints": [], "seeds": [1], "modes": {"a": {}}})", "blueprints");
    expect(R"({"seconds": 0.045, "blueprints": ["no-such-floor"], "seeds": [1], "modes": {"a": {}}})",
           "Blueprint no-such-floor");
    expect(
        R"({"seconds": 0.045, "blueprints": ["test-environment", "test-environment"], "seeds": [1], "modes": {"a": {}}})",
        "Duplicate blueprint");
    // Event logs are named by the floor's file name, which a file system may compare without case.
    expect(
        R"({"seconds": 0.045, "blueprints": ["test-environment", "Test-Environment.json"], "seeds": [1], "modes": {"a": {}}})",
        "Duplicate blueprint");
    expect(R"({"seconds": 0.045, "blueprints": ["test-environment"], "seeds": [], "modes": {"a": {}}})",
           "seeds");
    expect(R"({"seconds": 0.045, "blueprints": ["test-environment"], "seeds": [-1], "modes": {"a": {}}})",
           "seed");
    expect(
        R"({"seconds": 0.045, "blueprints": ["test-environment"], "seeds": [4294967296], "modes": {"a": {}}})",
        "seed");
    expect(R"({"seconds": 0.045, "blueprints": ["test-environment"], "seeds": [3, 3], "modes": {"a": {}}})",
           "Duplicate seed: 3");
    expect(sweep_text("{}"), "modes");
    expect(sweep_text(R"({"a b": {}})"), "Mode names");
    expect(sweep_text(R"({"Fast": {}, "fast": {}})"), "Duplicate mode: fast");
    expect(sweep_text(R"({"a": {"profle": "reciprocal"}})"), "modes.a: profle");
    expect(sweep_text(R"({"a": {"profile": "quick"}})"), "Unknown profile: quick");
    expect(sweep_text(R"({"a": {"makeWay": 1}})"), "makeway must be true or false");
    expect(sweep_text(R"({"a": {"horizon": 5.125}})"), "horizon must be at most 1024 steps");
    expect(sweep_text(R"({"a": {"speed": -1}})"), "speed");
    expect(sweep_text(R"({"a": []})"), "modes.a must be an object");
}

TEST_CASE("runs follow mode, floor, seed, and a filter chooses among them") {
    const auto sweep =
        parse(R"({"seconds": 0.045, "blueprints": ["test-environment", "1680x960+"], "seeds": [5, 3],
                                 "modes": {"b": {}, "a": {}}})");
    const auto all = sweep_runs(sweep);
    REQUIRE(all.size() == 8);
    const std::vector<std::tuple<std::size_t, std::size_t, std::uint32_t>> order{
        {0, 0, 5}, {0, 0, 3}, {0, 1, 5}, {0, 1, 3}, {1, 0, 5}, {1, 0, 3}, {1, 1, 5}, {1, 1, 3}};
    for (std::size_t i = 0; i < all.size(); ++i) {
        CAPTURE(i);
        CHECK(std::tuple(all[i].mode, all[i].floor, all[i].seed) == order[i]);
    }
    const auto one = sweep_runs(sweep, {.modes = {"a"}, .floors = {"1680x960+"}, .seeds = {3}});
    REQUIRE(one.size() == 1);
    CHECK(std::tuple(one[0].mode, one[0].floor, one[0].seed) ==
          std::tuple(std::size_t{1}, std::size_t{1}, 3u));
    CHECK(sweep_runs(sweep, {.modes = {}, .floors = {}, .seeds = {5}}).size() == 4);
    CHECK_THROWS_AS(sweep_runs(sweep, {.modes = {"c"}, .floors = {}, .seeds = {}}), std::runtime_error);
    CHECK_THROWS_AS(sweep_runs(sweep, {.modes = {}, .floors = {"3840x2400"}, .seeds = {}}),
                    std::runtime_error);
    CHECK_THROWS_AS(sweep_runs(sweep, {.modes = {}, .floors = {}, .seeds = {4}}), std::runtime_error);
}

TEST_CASE("a sweep's results do not depend on its threads and equal run_motion()'s") {
    // Long enough for the two profiles to steer apart.
    auto sweep = parse(sweep_text(R"({"improved": {}, "reciprocal": {"profile": "reciprocal"}})"));
    sweep.seconds = 15;
    const auto runs = sweep_runs(sweep);
    REQUIRE(runs.size() == 4);
    const auto alone = run_sweep(sweep, runs, 1);
    const auto pooled = run_sweep(sweep, runs, 4);
    REQUIRE(alone.size() == runs.size());
    REQUIRE(pooled.size() == runs.size());
    for (std::size_t i = 0; i < runs.size(); ++i) {
        CAPTURE(i);
        check_same(alone[i], pooled[i]);
        const auto direct = run_motion(sweep.floors[runs[i].floor].blueprint, runs[i].seed,
                                       sweep.modes[runs[i].mode].settings,
                                       sweep_ticks(sweep, sweep.modes[runs[i].mode]), false);
        check_same(direct, pooled[i]);
        CHECK(pooled[i].ticks == 3000);
    }
    // The profiles give the slots something to tell apart, so a run in the wrong slot shows.
    CHECK(alone[0].acceleration_change != alone[2].acceleration_change);
    CHECK(alone[1].acceleration_change != alone[3].acceleration_change);
}

TEST_CASE("the summary adds up and bounds the runs of each mode") {
    const auto sweep = parse(sweep_text(R"({"a": {}, "b": {}, "c": {}})"));
    const auto runs = sweep_runs(sweep, {.modes = {"a", "c"}, .floors = {}, .seeds = {}});
    REQUIRE(runs.size() == 4);
    std::vector<MotionRun> results(4);
    results[0].completed = 10;
    results[0].contacts = 2;
    results[0].contact_episodes = 1;
    results[0].stuck_at_end = 1;
    results[1].completed = 4;
    results[1].safety_stops = 3;
    results[2].completed = 7;
    results[3].completed = 7;
    results[3].contacts = 5;
    results[3].ticks = 300;
    results[3].seconds = 1.5;
    const auto summaries = summarize_sweep(sweep, runs, results);
    REQUIRE(summaries.size() == 2);
    CHECK(summaries[0].mode == "a");
    CHECK(summaries[0].runs == 2);
    CHECK(summaries[0].completed_mean == 7.0);
    CHECK(summaries[0].completed_min == 4);
    CHECK(summaries[0].completed_max == 10);
    CHECK(summaries[0].contacts == 2);
    CHECK(summaries[0].contact_episodes == 1);
    CHECK(summaries[0].runs_with_contacts == 1);
    CHECK(summaries[0].safety_stops == 3);
    CHECK(summaries[0].stuck_at_end == 1);
    CHECK(summaries[1].mode == "c");
    CHECK(summaries[1].completed_min == 7);
    CHECK(summaries[1].completed_max == 7);
    CHECK(summaries[1].runs_with_contacts == 1);
    CHECK(summaries[1].ticks == 300);
    CHECK(summaries[1].run_seconds == 1.5);
    std::ostringstream csv, table;
    write_sweep_summary_csv(csv, summaries);
    write_sweep_summary_table(table, summaries);
    CHECK(csv.str().find("a,2,7.00,4,10,2,1,1,3,1,0.000,0.000,0.000,0,0.0\n") != std::string::npos);
    CHECK(table.str().find("7.0 (4-10)") != std::string::npos);
}

TEST_CASE(
    "every bundled sweep file loads, and the convergence sweeps run the standard floors at four steps") {
    const auto directory = fixture_blueprint("test-environment").parent_path().parent_path() / "sweeps";
    for (const char *name : {"smoke.json", "standard.json", "head-on.json", "make-way.json",
                             "convergence.json", "convergence-profiles.json"}) {
        CAPTURE(name);
        CHECK_NOTHROW(load_sweep(directory / name));
    }
    const auto standard = load_sweep(directory / "standard.json");
    // The committed recording of the standard sweep has a line for each of its runs, in order.
    {
        std::ifstream in(directory / "standard.recording.csv");
        std::string line;
        REQUIRE(std::getline(in, line));
        CHECK(line.starts_with("mode,blueprint,seed,completed,"));
        CHECK(line.ends_with(",ticks,events,event_log"));
        for (const auto &run : sweep_runs(standard)) {
            REQUIRE(std::getline(in, line));
            CHECK(line.starts_with(standard.modes[run.mode].name + ',' + standard.floors[run.floor].name +
                                   ',' + std::to_string(run.seed) + ','));
        }
        CHECK_FALSE(std::getline(in, line));
    }
    const auto convergence = load_sweep(directory / "convergence.json");
    REQUIRE(convergence.floors.size() == standard.floors.size());
    for (std::size_t f = 0; f < standard.floors.size(); ++f)
        CHECK(convergence.floors[f].name == standard.floors[f].name);
    std::vector<unsigned> steps;
    for (const auto &mode : convergence.modes) {
        CAPTURE(mode.name);
        // Each mode differs from the defaults only in its step.
        const auto &m = mode.settings;
        const MotionSettings d;
        CHECK(m.profile == d.profile);
        CHECK(std::tuple(m.speed, m.acceleration_limit, m.horizon) ==
              std::tuple(d.speed, d.acceleration_limit, d.horizon));
        CHECK(std::tuple(m.path_planning, m.heatmap, m.route_recovery, m.parking_traffic, m.junction_traffic,
                         m.corridor_traffic, m.predictive_passing, m.make_way, m.departure_check,
                         m.right_of_way, m.safety_stop) ==
              std::tuple(d.path_planning, d.heatmap, d.route_recovery, d.parking_traffic, d.junction_traffic,
                         d.corridor_traffic, d.predictive_passing, d.make_way, d.departure_check,
                         d.right_of_way, d.safety_stop));
        steps.push_back(m.steps_per_second);
    }
    CHECK(steps == std::vector<unsigned>{200, 400, 800, 1600});
    // The sweep of the other profiles and policies: six configurations, each at the same four
    // steps and otherwise alike, on the same floors.
    const auto profiles = load_sweep(directory / "convergence-profiles.json");
    REQUIRE(profiles.floors.size() == standard.floors.size());
    for (std::size_t f = 0; f < standard.floors.size(); ++f)
        CHECK(profiles.floors[f].name == standard.floors[f].name);
    REQUIRE(profiles.modes.size() == 6 * steps.size());
    for (std::size_t m = 0; m < profiles.modes.size(); ++m) {
        CAPTURE(profiles.modes[m].name);
        auto mode = profiles.modes[m].settings;
        CHECK(mode.steps_per_second == steps[m % steps.size()]);
        const auto &first = profiles.modes[m - m % steps.size()].settings;
        mode.steps_per_second = first.steps_per_second;
        CHECK(std::tuple(mode.profile, mode.speed, mode.acceleration_limit, mode.horizon,
                         mode.steps_per_second) == std::tuple(first.profile, first.speed,
                                                              first.acceleration_limit, first.horizon,
                                                              first.steps_per_second));
        CHECK(std::tuple(mode.path_planning, mode.heatmap, mode.route_recovery, mode.parking_traffic,
                         mode.junction_traffic, mode.corridor_traffic, mode.predictive_passing, mode.make_way,
                         mode.departure_check, mode.right_of_way, mode.safety_stop) ==
              std::tuple(first.path_planning, first.heatmap, first.route_recovery, first.parking_traffic,
                         first.junction_traffic, first.corridor_traffic, first.predictive_passing,
                         first.make_way, first.departure_check, first.right_of_way, first.safety_stop));
    }
    // Every configuration but the defaults, which the convergence sweep runs.
    const MotionSettings defaults;
    for (std::size_t m = 0; m < profiles.modes.size(); m += steps.size()) {
        const auto &first = profiles.modes[m].settings;
        CHECK((first.profile != defaults.profile || first.predictive_passing || !first.safety_stop));
    }
}

TEST_CASE("the summary gives the times in seconds at each mode's step, over every floor and per floor") {
    // The same simulated seconds at 200 and 1600 steps per second are eight times the ticks.
    const auto sweep =
        parse(R"({"seconds": 1.5, "blueprints": ["test-environment", "1680x960+"], "seeds": [1],
                                 "modes": {"coarse": {}, "fine": {"stepsPerSecond": 1600}}})");
    const auto runs = sweep_runs(sweep);
    REQUIRE(runs.size() == 4);
    std::vector<MotionRun> results(4);
    for (std::size_t i = 0; i < runs.size(); ++i) {
        const std::uint64_t scale = runs[i].mode == 0 ? 1 : 8;
        // 0.5 s in SAFETY STOP on the first floor, 1 s on the second; contact and waiting alike.
        results[i].safety_stop_ticks = (runs[i].floor + 1) * 100 * scale;
        results[i].contact_ticks = (runs[i].floor + 1) * 20 * scale;
        results[i].waiting_ticks = (runs[i].floor + 1) * 300 * scale;
        results[i].completed = runs[i].floor == 0 ? 2 : 6;
    }
    const auto modes = summarize_sweep(sweep, runs, results);
    REQUIRE(modes.size() == 2);
    for (const auto &mode : modes) {
        CAPTURE(mode.mode);
        CHECK(mode.blueprint.empty());
        CHECK(mode.runs == 2);
        CHECK(mode.safety_stop_seconds == doctest::Approx(1.5));
        CHECK(mode.contact_seconds == doctest::Approx(0.3));
        CHECK(mode.waiting_seconds == doctest::Approx(4.5));
    }
    const auto floors = summarize_sweep(sweep, runs, results, true);
    REQUIRE(floors.size() == 4);
    CHECK(floors[0].mode == "coarse");
    CHECK(floors[0].blueprint == "test-environment");
    CHECK(floors[1].mode == "coarse");
    CHECK(floors[1].blueprint == "1680x960+");
    CHECK(floors[2].mode == "fine");
    CHECK(floors[2].blueprint == "test-environment");
    for (const auto &floor : floors) {
        CAPTURE(floor.mode);
        CAPTURE(floor.blueprint);
        const double share = floor.blueprint == "test-environment" ? 1 : 2;
        CHECK(floor.runs == 1);
        CHECK(floor.completed_mean == (share == 1 ? 2.0 : 6.0));
        CHECK(floor.safety_stop_seconds == doctest::Approx(0.5 * share));
        CHECK(floor.contact_seconds == doctest::Approx(0.1 * share));
        CHECK(floor.waiting_seconds == doctest::Approx(1.5 * share));
    }
    std::ostringstream csv;
    write_sweep_summary_csv(csv, floors, true);
    CHECK(csv.str().rfind("mode,blueprint,runs,", 0) == 0);
    CHECK(csv.str().find("\nfine,1680x960+,1,6.00,6,6,0,0,0,0,0,1.000,0.200,3.000,0,0.0\n") !=
          std::string::npos);
}

TEST_CASE("a comparison finds every changed counter and missing run, and ignores the times") {
    const auto sweep = parse(sweep_text(R"({"a": {}})"));
    const auto runs = sweep_runs(sweep);
    std::vector<MotionRun> results(2);
    results[0].completed = 3;
    results[1].completed = 5;
    const auto earlier = runs_csv(sweep, runs, results);
    CHECK(compare_sweep_runs(earlier, earlier, true).empty());

    auto timed = results;
    timed[0].seconds = 4;
    timed[0].ticks = 0;
    CHECK(compare_sweep_runs(earlier, runs_csv(sweep, runs, timed), true).empty());

    auto changed = results;
    changed[1].completed = 6;
    changed[1].safety_stop_ticks = 2;
    const auto differences = compare_sweep_runs(earlier, runs_csv(sweep, runs, changed), true);
    REQUIRE(differences.size() == 2);
    CHECK(differences[0] == "a/test-environment/2: completed 5 -> 6");
    CHECK(differences[1] == "a/test-environment/2: safety_stop_ticks 0 -> 2");

    // The movement's sum is written exactly, so a difference far below its sixth digit shows.
    auto finer = results;
    finer[0].acceleration_change = 1.0000000001;
    auto finest = results;
    finest[0].acceleration_change = 1.0000000002;
    CHECK(compare_sweep_runs(runs_csv(sweep, runs, finer), runs_csv(sweep, runs, finest), true).size() == 1);

    const std::vector<SweepRun> first{runs[0]};
    const auto part = runs_csv(sweep, first, std::vector<MotionRun>{results[0]});
    CHECK(compare_sweep_runs(earlier, part, false).empty());
    const auto missing = compare_sweep_runs(earlier, part, true);
    REQUIRE(missing.size() == 1);
    CHECK(missing[0] == "a/test-environment/2: not run in this sweep");
    const auto extra = compare_sweep_runs(part, earlier, true);
    REQUIRE(extra.size() == 1);
    CHECK(extra[0] == "a/test-environment/2: not in the earlier sweep");

    CHECK_THROWS_AS(compare_sweep_runs("mode,blueprint\n", earlier, true), std::runtime_error);
    CHECK_THROWS_AS(compare_sweep_runs(earlier + "a,b\n", earlier, true), std::runtime_error);
}

TEST_CASE("each run writes its event log, and the logs of two sweeps compare byte for byte") {
    const auto sweep = parse(sweep_text(R"({"a": {"profile": "reciprocal"}})"));
    const auto runs = sweep_runs(sweep);
    const auto root = std::filesystem::temp_directory_path() / "kinetra_i4sim_sweep_events";
    std::filesystem::remove_all(root);
    const auto results = run_sweep(sweep, runs, 2, root / "first");
    run_sweep(sweep, runs, 1, root / "second");
    for (const auto &result : results)
        CHECK(result.events.empty());
    for (const auto &run : runs)
        CHECK(std::filesystem::exists(root / "first" / sweep_event_file(sweep, run)));
    CHECK(sweep_event_file(sweep, runs[1]) == std::filesystem::path("a") / "test-environment-2.csv");
    CHECK(compare_sweep_events(sweep, runs, root / "first", root / "second").empty());
    {
        std::ofstream out(root / "second" / sweep_event_file(sweep, runs[0]), std::ios::app);
        out << "changed\n";
    }
    // The recording of the first sweep: a line per run with its counters, its events and the
    // fingerprint of its log. The second sweep's differs in the one log that changed.
    const auto table = runs_csv(sweep, runs, results);
    const auto recording = sweep_recording(table, sweep, runs, root / "first");
    CHECK(recording.starts_with("mode,blueprint,seed,completed,"));
    CHECK(std::count(recording.begin(), recording.end(), '\n') == std::ptrdiff_t(runs.size() + 1));
    CHECK(recording.find("elapsed_ms") == std::string::npos);
    CHECK(recording == sweep_recording(table, sweep, runs, root / "first"));
    CHECK(compare_sweep_recording(recording, recording, true).empty());
    const auto changed = sweep_recording(table, sweep, runs, root / "second");
    const auto changes = compare_sweep_recording(recording, changed, true);
    REQUIRE(changes.size() == 2);
    CHECK(changes[0].starts_with("a/test-environment/1: events "));
    CHECK(changes[1].starts_with("a/test-environment/1: event_log "));
    // A log with Windows line ends gives the recording of the same log without them.
    {
        const auto file = root / "second" / sweep_event_file(sweep, runs[0]);
        std::ifstream in(root / "first" / sweep_event_file(sweep, runs[0]), std::ios::binary);
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        for (char c; in.get(c);)
            out << (c == '\n' ? "\r\n" : std::string(1, c));
    }
    CHECK(sweep_recording(table, sweep, runs, root / "second") == recording);
    // One run alone compares with its line; the whole recording also misses the other.
    const std::vector<SweepRun> one{runs[1]};
    const auto part =
        sweep_recording(runs_csv(sweep, one, std::vector<MotionRun>{results[1]}), sweep, one, root / "first");
    CHECK(compare_sweep_recording(recording, part, false).empty());
    const auto missing = compare_sweep_recording(recording, part, true);
    REQUIRE(missing.size() == 1);
    CHECK(missing[0] == "a/test-environment/1: not run in this sweep");
    const auto extra = compare_sweep_recording(part, recording, true);
    REQUIRE(extra.size() == 1);
    CHECK(extra[0] == "a/test-environment/1: not in the recording");
    CHECK_THROWS_AS(compare_sweep_recording(table, recording, true), std::runtime_error);
    CHECK_THROWS_AS(sweep_recording(recording, sweep, runs, root / "first"), std::runtime_error);
    CHECK_THROWS_AS(sweep_recording(table, sweep, one, root / "first"), std::runtime_error);
    CHECK_THROWS_AS(sweep_recording(table, sweep, runs, root / "none"), std::runtime_error);

    {
        std::ofstream out(root / "second" / sweep_event_file(sweep, runs[0]), std::ios::app);
        out << "changed\n";
    }
    std::filesystem::remove(root / "first" / sweep_event_file(sweep, runs[1]));
    const auto differences = compare_sweep_events(sweep, runs, root / "first", root / "second");
    REQUIRE(differences.size() == 2);
    CHECK(differences[0] == "a/test-environment-1.csv: the event logs differ");
    CHECK(differences[1] == "a/test-environment-2.csv: no event log in the earlier sweep");
    std::filesystem::remove_all(root);
}
