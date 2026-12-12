// Dotio's record (dotio/record.h): which round beats the record of its difficulty. Headless:
// the file it is kept in has its own suite (record_file_tests.cpp), built with the runtime.
#include "dotio/record.h"

#include <doctest/doctest.h>

#include <limits>
#include <stdexcept>
#include <string>

namespace {

using dotio::Difficulty;
using dotio::Record;
using dotio::RecordBook;
using dotio::RoundNumbers;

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
