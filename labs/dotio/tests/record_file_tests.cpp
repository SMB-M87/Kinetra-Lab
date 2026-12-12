// The file of Dotio's record (dotio/presentation/record_file.h): it round-trips through a store
// in memory, a file that is no record book is set aside, and a newer build's file is kept. The
// rule that a round beats the record is tested headless, in record_tests.cpp.
#include "dotio/presentation/record_file.h"
#include "dotio/record.h"

#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>

#include <string>
#include <utility>

namespace {

using dotio::Difficulty;
using dotio::RecordBook;
using dotio::RoundNumbers;
using kinetra_lab::Document;

RoundNumbers round_of(Difficulty difficulty, float seconds, int kills, float bolt_speed = 12) {
    return {.difficulty = difficulty,
            .seconds_survived = seconds,
            .kills = kills,
            .highest_bolt_speed = bolt_speed};
}

} // namespace

TEST_CASE("the record file round-trips through a store") {
    kinetra_lab::MemoryStore store;
    const auto empty = dotio::load_records(store);
    CHECK(empty.status == Document::Read::fresh);
    CHECK(empty.book == RecordBook{});

    RecordBook book;
    CHECK(book.offer(round_of(Difficulty::easy, 12.25f, 3, 11.5f), true, "2026-12-10"));
    CHECK(book.offer(round_of(Difficulty::hard, 0.1f, 0, 15), true, "2026-12-12"));
    CHECK(dotio::save_records(store, book));
    CHECK(store.entries().size() == 1);
    CHECK(store.entries().front().name == dotio::record_entry);
    const auto loaded = dotio::load_records(store);
    CHECK(loaded.status == Document::Read::read);
    CHECK(loaded.book == book);

    const auto text = store.read(dotio::record_entry);
    REQUIRE(text);
    const auto document = nlohmann::json::parse(*text);
    CHECK(document.at("format") == "dotio.record");
    CHECK(document.at("version") == 1);
    CHECK(document.at("data").at("easy").at("kills") == 3);
    CHECK(document.at("data").at("easy").at("date") == "2026-12-10");
    CHECK(!document.at("data").contains("medium"));
}

TEST_CASE("a record file that is no record book is set aside, and a newer one is kept") {
    kinetra_lab::MemoryStore store;
    const std::string wrong =
        R"({"format": "dotio.record", "version": 1, "data": {"easy": {"seconds_survived": "long"}}})";
    store.write(dotio::record_entry, wrong);
    const auto broken = dotio::load_records(store);
    CHECK(broken.status == Document::Read::unreadable);
    CHECK(broken.book == RecordBook{});
    CHECK(!store.read(dotio::record_entry));
    CHECK(store.read(std::string(dotio::record_entry) + ".unreadable") == wrong);

    const std::string newer = R"({"format": "dotio.record", "version": 2, "data": {"easy": []}})";
    store.write(dotio::record_entry, newer);
    const auto kept = dotio::load_records(store);
    CHECK(kept.status == Document::Read::newer);
    CHECK(kept.book == RecordBook{});
    RecordBook book;
    CHECK(book.offer(round_of(Difficulty::easy, 1, 0), true, "2026-12-12"));
    CHECK(!dotio::save_records(store, book));
    CHECK(store.read(dotio::record_entry) == newer);
}

TEST_CASE("a record whose fields have the wrong kind is no record book") {
    const nlohmann::json good{
        {"seconds_survived", 12.5}, {"kills", 3}, {"highest_bolt_speed", 11}, {"date", "2026-12-12"}};
    CHECK(dotio::record_book({{"easy", good}}).best(Difficulty::easy)->kills == 3);
    for (const auto &[field, value] : {std::pair<const char *, nlohmann::json>{"kills", true},
                                       {"kills", 3.9},
                                       {"kills", -1},
                                       {"seconds_survived", true},
                                       {"highest_bolt_speed", "fast"},
                                       {"date", "12-12-2026"},
                                       {"date", 20261212}}) {
        auto record = good;
        record[field] = value;
        CHECK_THROWS((void)dotio::record_book({{"easy", record}}));
    }
}
