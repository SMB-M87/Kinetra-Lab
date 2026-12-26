#include "dotio/presentation/replay_file.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>

using namespace dotio;

namespace {

std::string kept_replay() {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v3-seed-42.txt");
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string dated(std::string text, int day) {
    const auto at = text.find("config date 2026-12-20");
    REQUIRE(at != std::string::npos);
    text.replace(at, 22, "config date 2026-11-" + std::to_string(10 + day));
    return text;
}

RecordBook records_of(const std::string &text) {
    const auto opening = open_replay(text);
    REQUIRE(opening.replay);
    const auto &run = *opening.replay;
    RecordBook book;
    for (std::size_t level = 0; level < difficulty_count; ++level)
        book.set(static_cast<Difficulty>(level),
                 Record{.seconds_survived = float(run.last_tick - run.first_tick) / 60.f,
                        .kills = run.kills,
                        .date = "2026-12-20"});
    return book;
}

}

TEST_CASE("replays are kept newest last under dotio/replays, the best run per difficulty pinned (#477)") {
    const auto text = kept_replay();
    REQUIRE(open_replay(text).replay);
    kinetra_lab::MemoryStore store;
    CHECK(keep_replay(store, false, text, "20261220-000000", 42, Difficulty::hard).best_kept);
    for (int run = 1; run <= 12; ++run) {
        const auto kept =
            keep_replay(store, false, dated(text, run), "20261220-0000" + std::to_string(10 + run), 42, {});
        CHECK(kept.kept);
        CHECK_FALSE(kept.best_kept);
    }
    const auto entries = store.entries();
    CHECK(entries.size() == kinetra_lab::budgets::dotio_replays_kept);
    CHECK(store.read(best_replay_entry(Difficulty::hard)));
    CHECK_FALSE(store.read(replay_entry("20261220-000000", 42)));
    CHECK(store.read(replay_entry("20261220-000022", 42)));

    const auto listed = list_replays(store, records_of(kept_replay()));
    REQUIRE(listed.size() == kinetra_lab::budgets::dotio_replays_kept);
    CHECK(listed.front().best);
    CHECK(listed.front().entry == "dotio/replays/best-hard.txt");
    CHECK(listed[1].entry == replay_entry("20261220-000022", 42));
    CHECK(listed[1].seed == 42);
    CHECK(listed[1].difficulty == Difficulty::hard);
    CHECK(listed[1].ticks > 0);
}

TEST_CASE(
    "the web keeps replays within its two megabytes, and a damaged entry is left out of the list (#477)") {
    const auto text = kept_replay();
    kinetra_lab::MemoryStore store;
    std::string large = text;
    while (large.size() <= kinetra_lab::budgets::dotio_web_replay_bytes)
        large += "\n";
    CHECK_FALSE(keep_replay(store, true, large, "20261220-000001", 42, {}).kept);
    CHECK(keep_replay(store, true, text, "20261220-000002", 42, {}).kept);
    CHECK(store.write("dotio/replays/20261220-000003-1.txt", "not a replay"));
    const auto listed = list_replays(store, records_of(kept_replay()));
    REQUIRE(listed.size() == 1);
    CHECK(listed.front().entry == replay_entry("20261220-000002", 42));
}

TEST_CASE("a store full of replays of an older version lists none and still keeps new ones (#247)") {
    const auto text = kept_replay();
    const auto records = records_of(text);
    const std::string header = "dotio-replay " + std::to_string(replay_version);
    REQUIRE(text.find(header) != std::string::npos);
    for (const std::string older : {"1", "2"}) {
        CAPTURE(older);
        auto before = text;
        before.replace(before.find(header), header.size(), "dotio-replay " + older);
        CHECK(open_replay(before).refusal == "Made by Dotio replay version " + older +
                                                 "; this Dotio plays version " +
                                                 std::to_string(replay_version) + ".");
        kinetra_lab::MemoryStore store;
        for (const auto difficulty :
             {Difficulty::easy, Difficulty::medium, Difficulty::hard, Difficulty::legendary})
            REQUIRE(store.write(best_replay_entry(difficulty), before));
        for (int run = 0; run < 10; ++run)
            REQUIRE(store.write(replay_entry("20261201-0000" + std::to_string(10 + run), 42), before));
        CHECK(list_replays(store, records).empty());
        const auto kept = keep_replay(store, false, text, "20261224-000001", 42, Difficulty::hard);
        CHECK(kept.kept);
        CHECK(kept.best_kept);
        CHECK(keep_replay(store, false, dated(text, 1), "20261224-000002", 42, std::nullopt).kept);
        const auto listed = list_replays(store, records);
        REQUIRE(listed.size() == 2);
        CHECK(listed[0].entry == best_replay_entry(Difficulty::hard));
        CHECK(listed[0].best);
        CHECK(listed[1].entry == replay_entry("20261224-000002", 42));
    }
}

TEST_CASE("a run that is the best is listed once, as the best (#477)") {
    kinetra_lab::MemoryStore store;
    const auto text = kept_replay();
    keep_replay(store, false, text, "20261220-000001", 42, Difficulty::hard);
    const auto listed = list_replays(store, records_of(kept_replay()));
    REQUIRE(listed.size() == 1);
    CHECK(listed.front().best);
}

TEST_CASE("a downloaded replay is named by its seed and date (#477)") {
    const auto opening = open_replay(kept_replay());
    REQUIRE(opening.replay);
    CHECK(replay_download_name(*opening.replay) == "dotio-replay-42-2026-12-20.txt");
}

TEST_CASE("a downloaded replay's name stays a file name whatever date the replay names (#477)") {
    auto opening = open_replay(kept_replay());
    REQUIRE(opening.replay);
    for (const std::string date : {"../../.config/autostart/run", "..\\..\\run", "/etc/run", "a/b"}) {
        CAPTURE(date);
        opening.replay->date = date;
        const auto name = replay_download_name(*opening.replay);
        CHECK(name.starts_with("dotio-replay-42"));
        CHECK(name.ends_with(".txt"));
        CHECK(name.find('/') == std::string::npos);
        CHECK(name.find('\\') == std::string::npos);
    }
}

TEST_CASE("a replay file's date counts only as YYYY-MM-DD, so a long one never reaches the list (#1230)") {
    const auto text = kept_replay();
    const std::string line = "config date 2026-12-20";
    REQUIRE(text.find(line) != std::string::npos);
    for (const auto &date : {std::string(1'000'000, 'W'), std::string("2026-12-200"),
                             std::string("20-12-2026"), std::string("2026-12-2x")}) {
        CAPTURE(date.size());
        auto changed = text;
        changed.replace(changed.find(line), line.size(), "config date " + date);
        kinetra_lab::MemoryStore store;
        CHECK(store.write(replay_entry("20261220-000001", 42), changed));
        const auto listed = list_replays(store, records_of(kept_replay()));
        REQUIRE(listed.size() == 1);
        CHECK(listed.front().date.empty());
    }
    const auto opening = open_replay(text);
    REQUIRE(opening.replay);
    CHECK(opening.replay->date == "2026-12-20");
}

TEST_CASE("a new best replaces its difficulty's best, and the best of each difficulty stays pinned (#477)") {
    const auto hard = kept_replay();
    auto legendary = hard;
    legendary.replace(legendary.find("config difficulty hard"), 22, "config difficulty legendary");
    REQUIRE(open_replay(legendary).replay);
    kinetra_lab::MemoryStore store;
    CHECK(keep_replay(store, false, dated(hard, 1), "20261220-000001", 42, Difficulty::hard).best_kept);
    CHECK(keep_replay(store, false, dated(hard, 2), "20261220-000002", 42, Difficulty::hard).best_kept);
    CHECK(keep_replay(store, false, legendary, "20261220-000003", 42, Difficulty::legendary).best_kept);
    for (int run = 1; run <= 12; ++run)
        CHECK(keep_replay(store, false, dated(hard, run), "20261220-0001" + std::to_string(10 + run), 42, {})
                  .kept);
    const auto listed = list_replays(store, records_of(kept_replay()));
    REQUIRE(listed.size() >= 2);
    CHECK(listed[0].entry == best_replay_entry(Difficulty::legendary));
    CHECK(listed[0].best);
    CHECK(listed[1].entry == best_replay_entry(Difficulty::hard));
    CHECK(listed[1].best);
    CHECK(listed[1].date == "2026-11-12");
    for (std::size_t i = 2; i < listed.size(); ++i)
        CHECK_FALSE(listed[i].best);
}

TEST_CASE("only the run of the current record is the best run, and a run is listed once either way (#1120)") {
    const auto text = kept_replay();
    const auto records = records_of(text);
    const auto record = records.best(Difficulty::hard).value();
    kinetra_lab::MemoryStore store;
    keep_replay(store, false, text, "20261220-000001", 42, Difficulty::hard);
    CHECK(best_replay(store, records, 42, Difficulty::hard));
    CHECK(list_replays(store, records).front().best);

    auto longer = record, killer = record;
    longer.seconds_survived += 1.f / 60;
    killer.kills += 1;
    for (const auto &other : {std::optional(longer), std::optional(killer), std::optional<Record>()}) {
        RecordBook changed;
        changed.set(Difficulty::hard, other);
        CHECK_FALSE(best_replay(store, changed, 42, Difficulty::hard));
        const auto listed = list_replays(store, changed);
        REQUIRE(listed.size() == 1);
        CHECK_FALSE(listed.front().best);
        CHECK(listed.front().entry == replay_entry("20261220-000001", 42));
    }
    CHECK(store.read(best_replay_entry(Difficulty::hard)) == text);
}
