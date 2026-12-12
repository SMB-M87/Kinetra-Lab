// Dotio's record (dotio/record.h): which round beats the record of its difficulty, and the file
// it is kept in (dotio/presentation/record_file.h), through a store in memory and without a
// window.
#include "dotio/presentation/record_file.h"
#include "dotio/record.h"

#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>

#include <limits>
#include <stdexcept>
#include <string>

namespace {

using dotio::Difficulty;
using dotio::Record;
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

TEST_CASE("a longer round replaces the record of its difficulty only") {
    RecordBook book;
    CHECK(!book.best(Difficulty::medium));
    CHECK(book.offer(round_of(Difficulty::medium, 30, 4, 13), true, "2026-12-10"));
    CHECK(book.best(Difficulty::medium) ==
          Record{.seconds_survived = 30, .kills = 4, .highest_bolt_speed = 13, .date = "2026-12-10"});
    CHECK(!book.best(Difficulty::easy));
    CHECK(!book.best(Difficulty::hard));

    CHECK(!book.offer(round_of(Difficulty::medium, 29.5f, 40), true, "2026-12-11"));
    CHECK(book.offer(round_of(Difficulty::medium, 31, 0, 11), true, "2026-12-12"));
    CHECK(book.best(Difficulty::medium) ==
          Record{.seconds_survived = 31, .kills = 0, .highest_bolt_speed = 11, .date = "2026-12-12"});

    CHECK(book.offer(round_of(Difficulty::hard, 5, 1), true, "2026-12-12"));
    CHECK(book.best(Difficulty::medium)->seconds_survived == 31);
    CHECK(book.best(Difficulty::hard)->seconds_survived == 5);
}

TEST_CASE("a tie on time goes to more kills, and an equal round keeps the old record") {
    RecordBook book;
    CHECK(book.offer(round_of(Difficulty::easy, 20, 3), true, "2026-12-10"));
    CHECK(!book.offer(round_of(Difficulty::easy, 20, 2), true, "2026-12-11"));
    CHECK(!book.offer(round_of(Difficulty::easy, 20, 3), true, "2026-12-11"));
    CHECK(book.best(Difficulty::easy)->date == "2026-12-10");
    CHECK(book.offer(round_of(Difficulty::easy, 20, 4), true, "2026-12-12"));
    CHECK(book.best(Difficulty::easy)->kills == 4);
}

TEST_CASE("a round that does not count changes nothing") {
    RecordBook book;
    CHECK(!book.offer(round_of(Difficulty::hard, 100, 50), false, "2026-12-12"));
    CHECK(book == RecordBook{});
    CHECK(book.offer(round_of(Difficulty::hard, 10, 1), true, "2026-12-12"));
    CHECK(!book.offer(round_of(Difficulty::hard, 100, 50), false, "2026-12-12"));
    CHECK(book.best(Difficulty::hard)->seconds_survived == 10);
}

TEST_CASE("a round with impossible numbers is refused") {
    RecordBook book;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto infinity = std::numeric_limits<float>::infinity();
    CHECK_THROWS_AS(book.offer(round_of(Difficulty::easy, -1, 0), true, ""), std::invalid_argument);
    CHECK_THROWS_AS(book.offer(round_of(Difficulty::easy, nan, 0), true, ""), std::invalid_argument);
    CHECK_THROWS_AS(book.offer(round_of(Difficulty::easy, infinity, 0), true, ""), std::invalid_argument);
    CHECK_THROWS_AS(book.offer(round_of(Difficulty::easy, 1, -1), true, ""), std::invalid_argument);
    CHECK_THROWS_AS(book.offer(round_of(Difficulty::easy, 1, 0, nan), true, ""), std::invalid_argument);
    CHECK(book == RecordBook{});
}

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
