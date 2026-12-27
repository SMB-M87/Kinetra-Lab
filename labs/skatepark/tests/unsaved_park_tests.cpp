#include "build_helpers.h"
#include "parks_helpers.h"

#include "skatepark/unsaved_park.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <utility>

using skatepark::unsaved_entry;
using skatepark::unsaved_seconds;
using skatepark::UnsavedPark;
using skatepark::testing::field;
using skatepark::testing::field_start;
using skatepark::testing::MoodyStore;

namespace {

struct Bench {
    std::shared_ptr<MoodyStore> store{std::make_shared<MoodyStore>()};
    skatepark::Park park{field(1)};
    skatepark::Spot start{field_start};
    std::string name{"My park"}, entry{"skatepark/scenes/my-park.json"};

    skatepark::UnsavedNow now(bool unsaved = true) const { return {park, start, name, entry, unsaved}; }
    std::string text() const { return store->read(unsaved_entry).value_or(""); }
};

std::string wrapped(const std::string &park) {
    return kinetra_lab::encode_scene(skatepark::unsaved_format, skatepark::unsaved_version, "A", "",
                                     {{"entry", ""}, {"park", park}});
}

}

TEST_CASE("What was built and not saved is there for the next start, with its name, start and file") {
    Bench bench;
    UnsavedPark(bench.store, false).follow(bench.now(), 0);

    UnsavedPark next(bench.store, false);
    REQUIRE(next.waiting());
    CHECK(next.waiting()->file.ridable());
    const auto found = next.resume();
    CHECK_FALSE(next.waiting());
    CHECK(found.entry == bench.entry);
    CHECK(found.file.kept.name == bench.name);
    CHECK(found.file.kept.park == bench.park);
    CHECK(found.file.kept.start.place.x == field_start.place.x);
    CHECK(found.file.kept.start.turn == field_start.turn);
    CHECK_FALSE(bench.text().empty());
}

TEST_CASE("The first change is written at once and the next ones at most once every few seconds") {
    Bench bench;
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    auto before = bench.text();
    REQUIRE_FALSE(before.empty());
    int writes = 0;
    constexpr int frames = 600;
    constexpr double frame = 1. / 60;
    for (int each = 0; each < frames; ++each) {
        bench.start.place.x = static_cast<float>(each % 7);
        copy.follow(bench.now(), frame);
        if (auto now = bench.text(); now != before) {
            ++writes;
            before = std::move(now);
        }
    }
    CHECK(writes >= 1);
    CHECK(writes <= static_cast<int>(frames * frame / unsaved_seconds));
}

TEST_CASE("Closing keeps the change that was still waiting for its turn") {
    Bench bench;
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    bench.park = field(2);
    copy.follow(bench.now(), 0.01);
    CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == field(1));
    copy.close(bench.now());
    CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == field(2));
}

TEST_CASE("A saved park and a session that is left without saving leave nothing behind") {
    Bench bench;
    UnsavedPark saved(bench.store, false);
    saved.follow(bench.now(), 0);
    saved.follow(bench.now(false), 0);
    CHECK(bench.text().empty());

    UnsavedPark left(bench.store, false);
    left.follow(bench.now(), 0);
    left.leave();
    left.close(bench.now());
    CHECK(bench.text().empty());
}

TEST_CASE("A copy that waits for an answer is neither overwritten nor removed") {
    Bench bench;
    UnsavedPark(bench.store, false).follow(bench.now(), 0);
    const auto text = bench.text();
    bench.park = field(3);
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 10);
    copy.follow(bench.now(false), 10);
    copy.close(bench.now());
    CHECK(bench.text() == text);
}

TEST_CASE("A silent session reads and writes nothing") {
    Bench bench;
    UnsavedPark(bench.store, false).follow(bench.now(), 0);
    const auto text = bench.text();
    bench.park = field(3);
    UnsavedPark silent(bench.store, true);
    CHECK_FALSE(silent.waiting());
    silent.follow(bench.now(), 10);
    silent.follow(bench.now(false), 10);
    silent.close(bench.now());
    silent.leave();
    CHECK(bench.text() == text);
}

TEST_CASE("A broken, hostile or newer copy waits with words and without a park") {
    using skatepark::testing::deeply_nested;
    const auto newer = kinetra_lab::encode_scene(skatepark::unsaved_format, skatepark::unsaved_version + 1,
                                                 "A", "", {{"park", 3}});
    const std::string good = skatepark::write_park(skatepark::testing::kept_field("A")).text;
    const std::string huge(2 * skatepark::park_file_limit + 1, ' ');
    for (const std::string &text :
         {std::string(), std::string("{"), std::string("\xff\xfe"), good, newer, huge, wrapped(""),
          wrapped("{}"), wrapped(deeply_nested("format")), wrapped(deeply_nested("version")),
          wrapped(skatepark::testing::newer_park("B")), deeply_nested("format"), deeply_nested("version"),
          kinetra_lab::encode_scene(skatepark::unsaved_format, skatepark::unsaved_version, "A", "",
                                    {{"entry", 4}, {"park", good}})}) {
        CAPTURE(text.substr(0, 60));
        Bench bench;
        REQUIRE(bench.store->write(unsaved_entry, text));
        UnsavedPark copy(bench.store, false);
        REQUIRE(copy.waiting());
        CHECK_FALSE(copy.waiting()->file.ridable());
        CHECK(copy.waiting()->file.kept.park.empty());
        copy.drop();
        CHECK(copy.message().empty());
        CHECK_FALSE(bench.store->read(unsaved_entry));
    }
}

TEST_CASE("A copy with a floor hidden by the grass waits with the reason and stays until it is dropped") {
    Bench bench;
    const auto text = skatepark::testing::copy_with_a_hidden_floor();
    REQUIRE(bench.store->write(unsaved_entry, text));
    UnsavedPark copy(bench.store, false);
    REQUIRE(copy.waiting());
    CHECK(copy.waiting()->file.message == skatepark::testing::hidden_floor_told);
    CHECK(copy.waiting()->file.kept.park.empty());
    copy.follow(bench.now(), 10);
    copy.close(bench.now());
    CHECK(bench.text() == text);
    copy.drop();
    CHECK(copy.message().empty());
    CHECK(bench.text().empty());
    copy.follow(bench.now(), 0);
    CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == bench.park);
}

TEST_CASE("A full disk and a refused write are told once and a later write goes through") {
    for (const auto mood : {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing}) {
        Bench bench;
        bench.store->feels(mood);
        UnsavedPark copy(bench.store, false);
        CHECK_NOTHROW(copy.follow(bench.now(), 0));
        CHECK_FALSE(copy.message().empty());
        CHECK(bench.text().empty());
        bench.store->feels(MoodyStore::Mood::fine);
        copy.follow(bench.now(), unsaved_seconds);
        CHECK(copy.message().empty());
        CHECK_FALSE(bench.text().empty());
    }
}

TEST_CASE("A copy that cannot be removed is told and tried again later") {
    Bench bench;
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    bench.store->feels(MoodyStore::Mood::refuses_removing);
    CHECK_NOTHROW(copy.follow(bench.now(false), 0));
    CHECK_FALSE(copy.message().empty());
    CHECK_FALSE(bench.text().empty());
    bench.store->feels(MoodyStore::Mood::fine);
    copy.follow(bench.now(false), 0.1);
    CHECK_FALSE(bench.text().empty());
    copy.follow(bench.now(false), unsaved_seconds);
    CHECK(bench.text().empty());
    CHECK(copy.message().empty());
}

TEST_CASE("A store that cannot be listed offers nothing and stops nothing") {
    Bench bench;
    bench.store->feels(MoodyStore::Mood::refuses_listing);
    CHECK_NOTHROW(UnsavedPark(bench.store, false));
    CHECK_FALSE(UnsavedPark(bench.store, false).waiting());
}

TEST_CASE("The park that comes with Skatepark is written and read back whole") {
    Bench bench;
    bench.park = skatepark::reference_park();
    bench.start = skatepark::reference_start();
    UnsavedPark(bench.store, false).follow(bench.now(), 0);
    CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == bench.park);
}

TEST_CASE("Every park the builder makes comes back whole, though it is written without the full check") {
    for (unsigned seed = 1; seed <= 12; ++seed) {
        CAPTURE(seed);
        Bench bench;
        bench.park = skatepark::testing::random_builder(seed, 60).park();
        bench.start = {};
        REQUIRE(bench.park.size() > 1);
        UnsavedPark(bench.store, false).follow(bench.now(), 0);
        const UnsavedPark next(bench.store, false);
        REQUIRE(next.waiting());
        CHECK(next.waiting()->file.message == "");
        CHECK(next.waiting()->file.kept.park == bench.park);
    }
}

TEST_CASE("A park from a file with a very long name comes back too") {
    Bench bench;
    bench.entry = "skatepark/scenes/" + std::string(200, 'a') + ".json";
    REQUIRE(kinetra_lab::valid_entry_name(bench.entry));
    UnsavedPark(bench.store, false).follow(bench.now(), 0);
    const UnsavedPark next(bench.store, false);
    REQUIRE(next.waiting());
    CHECK(next.waiting()->file.message == "");
    CHECK(next.waiting()->file.kept.park == bench.park);
    CHECK(next.waiting()->entry == bench.entry);
}

TEST_CASE("A write that fails leaves the copy before it whole") {
    for (const auto mood : {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing}) {
        Bench bench;
        UnsavedPark copy(bench.store, false);
        copy.follow(bench.now(), 0);
        bench.store->feels(mood);
        bench.park = field(2);
        copy.close(bench.now());
        const UnsavedPark next(bench.store, false);
        REQUIRE(next.waiting());
        CHECK(next.waiting()->file.kept.park == field(1));
    }
}

TEST_CASE("Once nothing is unsaved, there is no warning left that it cannot be kept") {
    for (const auto mood : {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing}) {
        Bench bench;
        bench.store->feels(mood);
        UnsavedPark copy(bench.store, false);
        copy.follow(bench.now(), 0);
        REQUIRE_FALSE(copy.message().empty());
        bench.store->feels(MoodyStore::Mood::fine);
        copy.follow(bench.now(false), unsaved_seconds);
        CHECK(copy.message() == "");
    }
}

TEST_CASE("A copy goes at once after a save, also when the write before it was refused") {
    Bench bench;
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    bench.park = field(2);
    bench.store->feels(MoodyStore::Mood::full);
    copy.follow(bench.now(), unsaved_seconds);
    CHECK_FALSE(copy.message().empty());
    CHECK_FALSE(bench.text().empty());
    bench.store->feels(MoodyStore::Mood::fine);
    copy.follow(bench.now(false), 0);
    CHECK(bench.text().empty());
    CHECK(copy.message().empty());
}

TEST_CASE("A copy that could not be read at the start is never written over") {
    Bench bench;
    UnsavedPark(bench.store, false).follow(bench.now(), 0);
    const auto text = bench.text();
    bench.store->feels(MoodyStore::Mood::refuses_reading);
    UnsavedPark copy(bench.store, false);
    CHECK_FALSE(copy.waiting());
    bench.park = field(3);
    CHECK_NOTHROW(copy.follow(bench.now(), 0));
    CHECK(copy.message().find("could not be read") != std::string::npos);
    bench.store->feels(MoodyStore::Mood::fine);
    CHECK(bench.text() == text);
    copy.follow(bench.now(), unsaved_seconds);
    copy.close(bench.now());
    CHECK(bench.text() == text);
    copy.follow(bench.now(false), unsaved_seconds);
    copy.leave();
    CHECK(bench.text() == text);
}

TEST_CASE("After a failed read with no copy there, the park is kept as soon as the store answers") {
    Bench bench;
    bench.store->feels(MoodyStore::Mood::refuses_reading);
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    bench.store->feels(MoodyStore::Mood::fine);
    CHECK(bench.text().empty());
    copy.follow(bench.now(), unsaved_seconds);
    CHECK(copy.message().empty());
    CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == bench.park);
}

TEST_CASE("A folder that cannot be listed still gives the copy back, and a change does not replace it") {
    Bench bench;
    UnsavedPark(bench.store, false).follow(bench.now(), 0);
    const auto text = bench.text();
    bench.store->feels(MoodyStore::Mood::refuses_listing);
    UnsavedPark copy(bench.store, false);
    REQUIRE(copy.waiting());
    CHECK(copy.waiting()->file.kept.park == field(1));
    bench.park = field(3);
    copy.follow(bench.now(), unsaved_seconds);
    CHECK(bench.text() == text);
}

TEST_CASE("A park whose start is beside it is not kept, and that is told") {
    Bench bench;
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    const auto text = bench.text();
    bench.start.place = {100, 100};
    copy.follow(bench.now(), unsaved_seconds);
    CHECK(copy.message().find("start") != std::string::npos);
    CHECK(bench.text() == text);
    bench.start = field_start;
    bench.park = field(2);
    copy.follow(bench.now(), unsaved_seconds);
    CHECK(copy.message().empty());
}

TEST_CASE("A copy that another window removed is written again, while building and on closing") {
    for (const bool closes : {true, false}) {
        CAPTURE(closes);
        Bench bench;
        UnsavedPark copy(bench.store, false);
        copy.follow(bench.now(), 0);
        copy.follow(bench.now(), 0.1);
        UnsavedPark(bench.store, false).drop();
        REQUIRE(bench.text().empty());
        if (closes)
            copy.close(bench.now());
        else
            copy.follow(bench.now(), unsaved_seconds);
        REQUIRE(UnsavedPark(bench.store, false).waiting());
        CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == bench.park);
    }
}

TEST_CASE("Going back to the kept park takes the message away at once, whatever refused the change") {
    using Mood = MoodyStore::Mood;
    for (const auto mood : {Mood::fine, Mood::full, Mood::refuses_writing}) {
        CAPTURE(static_cast<int>(mood));
        Bench bench;
        UnsavedPark copy(bench.store, false);
        copy.follow(bench.now(), 0);
        const auto text = bench.text();
        bench.store->feels(mood);
        if (mood == Mood::fine)
            bench.start.place = {100, 100};
        else
            bench.park = field(2);
        copy.follow(bench.now(), unsaved_seconds);
        REQUIRE_FALSE(copy.message().empty());
        bench.park = field(1);
        bench.start = field_start;
        copy.follow(bench.now(), 0.01);
        CHECK(copy.message().empty());
        CHECK(bench.text() == text);
    }
}

TEST_CASE("A copy that another window removed and that cannot be written again keeps its message") {
    Bench bench;
    UnsavedPark copy(bench.store, false);
    copy.follow(bench.now(), 0);
    UnsavedPark(bench.store, false).drop();
    bench.store->feels(MoodyStore::Mood::full);
    copy.follow(bench.now(), unsaved_seconds);
    CHECK(copy.message().find("no room") != std::string::npos);
    copy.follow(bench.now(), 0.01);
    CHECK(copy.message().find("no room") != std::string::npos);
    bench.store->feels(MoodyStore::Mood::fine);
    copy.follow(bench.now(), unsaved_seconds);
    CHECK(copy.message().empty());
    CHECK(UnsavedPark(bench.store, false).waiting()->file.kept.park == bench.park);
}

TEST_CASE("A copy that is too large is refused too when the folder cannot be listed") {
    Bench bench;
    bench.store->write(unsaved_entry, std::string(2 * skatepark::park_file_limit + 1, ' '));
    bench.store->feels(MoodyStore::Mood::refuses_listing);
    const UnsavedPark copy(bench.store, false);
    REQUIRE(copy.waiting());
    CHECK(copy.waiting()->file.message.find("too large") != std::string::npos);
}
