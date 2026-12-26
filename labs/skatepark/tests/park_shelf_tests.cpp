#include "parks_helpers.h"

#include "skatepark/park_shelf.h"

#include <doctest/doctest.h>

#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using skatepark::ParkShelf;
using skatepark::testing::field;
using skatepark::testing::kept_field;
using skatepark::testing::MoodyStore;

namespace {

struct Shelf {
    std::shared_ptr<MoodyStore> store = std::make_shared<MoodyStore>();
    ParkShelf shelf{store};

    void look() {
        shelf.look();
        while (shelf.read_next()) {
        }
    }
    std::vector<std::string> names() {
        look();
        std::vector<std::string> names;
        for (const auto &park : shelf.parks())
            names.push_back(park.name);
        return names;
    }
    std::string text(const std::string &entry) const { return store->read(entry).value_or(""); }
};

}

TEST_CASE("A kept park is listed with its name and parts, and opens as the same park and start") {
    Shelf mine;
    const auto kept = kept_field("Street", 2);
    const auto done = mine.shelf.keep(kept);
    REQUIRE(done.done());
    CHECK(done.entry == "skatepark/scenes/street.json");
    CHECK(mine.names() == std::vector<std::string>{"Street"});
    CHECK(mine.shelf.parks().front().parts == 3);
    const auto file = mine.shelf.open(done.entry);
    REQUIRE(file.ridable());
    CHECK(file.kept.park == kept.park);
    CHECK(file.kept.start.place.x == kept.start.place.x);
    CHECK(file.kept.start.turn == kept.start.turn);
}

TEST_CASE("Names that give one file name each get a file of their own, and nothing is replaced") {
    Shelf mine;
    const std::vector<std::string> names{"My park", "My park!", "my_park", "Парк", "公园", "!!!"};
    for (std::size_t each = 0; each < names.size(); ++each)
        REQUIRE(mine.shelf.keep(kept_field(names[each], static_cast<int>(each))).done());
    mine.look();
    REQUIRE(mine.shelf.parks().size() == names.size());
    for (std::size_t each = 0; each < names.size(); ++each) {
        const auto *park = mine.shelf.named(names[each]);
        REQUIRE(park);
        CHECK(mine.shelf.open(park->entry).kept.park == field(static_cast<int>(each)));
    }
    CHECK(mine.shelf.named("My park!")->entry == "skatepark/scenes/my-park-2.json");
}

TEST_CASE(
    "A broken, a newer and a deeply nested file stay in the list with a message and are never replaced") {
    Shelf mine;
    const std::vector<std::pair<std::string, std::string>> files{
        {"skatepark/scenes/broken.json", "{ not a park"},
        {"skatepark/scenes/deep-format.json", skatepark::testing::deeply_nested("format")},
        {"skatepark/scenes/deep-version.json", skatepark::testing::deeply_nested("version")},
        {"skatepark/scenes/future.json", skatepark::testing::newer_park("Future")}};
    for (const auto &[entry, text] : files)
        mine.store->write(entry, text);
    mine.store->write("skatepark/scenes/other.txt", "not listed");
    mine.store->write("skatepark/scenes/deeper/other.json", "not listed");
    mine.store->write("demo/scenes/other.json", "not listed");
    CHECK(mine.names() == std::vector<std::string>{"broken", "deep-format", "deep-version", "Future"});
    for (const auto &park : mine.shelf.parks()) {
        CHECK_FALSE(park.opens());
        CHECK_FALSE(park.message.empty());
        CHECK_FALSE(mine.shelf.rename(park.entry, "New").done());
        CHECK_FALSE(mine.shelf.copy(park.entry).done());
    }
    CHECK(mine.shelf.open("skatepark/scenes/future.json").newer);
    for (const auto *name : {"Broken", "Deep format", "Deep version", "Future"})
        CHECK(mine.shelf.keep(kept_field(name)).done());
    for (const auto &[entry, text] : files)
        CHECK(mine.text(entry) == text);
    CHECK(mine.names().size() == 8);
}

TEST_CASE("A renamed park keeps its file, park and start") {
    Shelf mine;
    const auto entry = mine.shelf.keep(kept_field("Street", 2)).entry;
    const auto done = mine.shelf.rename(entry, "Plaza");
    CHECK(done.done());
    CHECK(done.entry == entry);
    CHECK(mine.names() == std::vector<std::string>{"Plaza"});
    CHECK(mine.shelf.open(entry).kept.park == field(2));
    CHECK_FALSE(mine.shelf.rename(entry, "").done());
    CHECK_FALSE(mine.shelf.rename(entry, std::string(61, 'a')).done());
    CHECK_FALSE(mine.shelf.rename("skatepark/scenes/gone.json", "Plaza").done());
    CHECK(mine.names() == std::vector<std::string>{"Plaza"});
}

TEST_CASE("Every copy has a name of its own, also when the name is as long as a name can be") {
    Shelf mine;
    const auto entry = mine.shelf.keep(kept_field("Street", 1)).entry;
    CHECK(mine.shelf.copy(entry).name == "Street copy");
    CHECK(mine.shelf.copy(entry).name == "Street copy 2");
    CHECK(mine.shelf.copy(entry).name == "Street copy 3");
    CHECK(mine.names().size() == 4);
    std::string wide;
    for (int each = 0; each < 30; ++each)
        wide += "é";
    const auto longest = mine.shelf.keep(kept_field(wide, 2)).entry;
    for (int each = 0; each < 12; ++each) {
        const auto copy = mine.shelf.copy(longest);
        REQUIRE(copy.done());
        CHECK(copy.name.size() <= kinetra_lab::scene_name_longest);
        CHECK(kinetra_lab::valid_utf8(copy.name));
        CHECK(mine.shelf.open(copy.entry).kept.park == field(2));
    }
    CHECK(mine.names().size() == 17);
}

TEST_CASE("A removed park is gone and the others stay, also while the list is still being read") {
    Shelf mine;
    for (const auto *name : {"Ann", "Bob", "Cas"})
        REQUIRE(mine.shelf.keep(kept_field(name)).done());
    mine.shelf.look();
    REQUIRE(mine.shelf.read_next());
    REQUIRE(mine.shelf.read_next());
    CHECK(mine.shelf.remove("skatepark/scenes/ann.json").done());
    CHECK(mine.shelf.read_next());
    CHECK_FALSE(mine.shelf.read_next());
    CHECK(mine.names() == std::vector<std::string>{"Bob", "Cas"});
}

TEST_CASE("A full or refusing disk says so and leaves every park as it was") {
    Shelf mine;
    const auto entry = mine.shelf.keep(kept_field("Street", 1)).entry;
    const auto before = mine.text(entry);
    for (const auto mood : {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing}) {
        mine.store->feels(mood);
        CHECK_FALSE(mine.shelf.keep(kept_field("Plaza")).done());
        CHECK_FALSE(mine.shelf.replace(entry, kept_field("Street", 3)).done());
        CHECK_FALSE(mine.shelf.rename(entry, "Plaza").done());
        CHECK_FALSE(mine.shelf.copy(entry).done());
        CHECK(mine.names() == std::vector<std::string>{"Street"});
        CHECK(mine.text(entry) == before);
    }
    mine.store->feels(MoodyStore::Mood::refuses_removing);
    CHECK_FALSE(mine.shelf.remove(entry).done());
    CHECK(mine.names() == std::vector<std::string>{"Street"});
    mine.store->feels(MoodyStore::Mood::refuses_listing);
    mine.look();
    CHECK(mine.shelf.parks().empty());
    CHECK(mine.shelf.message() == "Your parks could not be listed: the folder is locked");
    CHECK_FALSE(mine.shelf.keep(kept_field("Plaza")).done());
}

TEST_CASE("A park that could not be read is told apart from one that is gone or damaged") {
    Shelf mine;
    const auto entry = mine.shelf.keep(kept_field("Street", 1)).entry;
    for (const auto mood : {MoodyStore::Mood::refuses_listing, MoodyStore::Mood::refuses_reading}) {
        mine.store->feels(mood);
        const auto file = mine.shelf.open(entry);
        CHECK(file.unread);
        CHECK_FALSE(file.ridable());
    }
    mine.store->feels(MoodyStore::Mood::fine);
    CHECK_FALSE(mine.shelf.open(entry).unread);
    CHECK(mine.shelf.open(entry).ridable());
    mine.store->write(entry, "{");
    CHECK_FALSE(mine.shelf.open(entry).unread);
    CHECK_FALSE(mine.shelf.open(entry).ridable());
    mine.store->remove(entry);
    CHECK_FALSE(mine.shelf.open(entry).unread);
    CHECK_FALSE(mine.shelf.open(entry).ridable());
}

TEST_CASE("Only an entry in the folder of the parks can hold a park of the player") {
    CHECK(skatepark::ParkShelf::keeps("skatepark/scenes/mine.json"));
    for (const auto *entry : {"", "skatepark/scenes/", "skatepark/scenes/.json", "skatepark/scenes/mine.txt",
                              "skatepark/scenes/a/b.json", "skatepark/scenes/a b.json",
                              "skatepark/unsaved.json", "reversi/mine.json"})
        CHECK_FALSE(skatepark::ParkShelf::keeps(entry));
}

TEST_CASE("The spaces around a name do not count") {
    CHECK(skatepark::trimmed("  My park ") == "My park");
    CHECK(skatepark::trimmed("a") == "a");
    CHECK(skatepark::trimmed("   ").empty());
    CHECK(skatepark::trimmed("").empty());
}

TEST_CASE("Parks stand in the order of their numbers, also after a new one is kept") {
    Shelf mine;
    for (const int number : {10, 2, 1, 11})
        REQUIRE(mine.shelf.keep(kept_field("Park " + std::to_string(number))).done());
    const std::vector<std::string> kept{"Park 1", "Park 2", "Park 10", "Park 11"};
    std::vector<std::string> shown;
    for (const auto &park : mine.shelf.parks())
        shown.push_back(park.name);
    CHECK(shown == kept);
    CHECK(mine.names() == kept);
    CHECK(mine.shelf.new_name() == "Park 3");
    for (const auto *entry : {"007", "7", "07", "7a", "a7", "a07"})
        mine.store->write("skatepark/scenes/" + std::string(entry) + ".json", "{");
    const auto names = mine.names();
    CHECK(names == std::vector<std::string>{"007", "07", "7", "7a", "a07", "a7", "Park 1", "Park 2",
                                            "Park 10", "Park 11"});
}

TEST_CASE("A park from outside gets a free name and file, and the same park is found again") {
    Shelf mine;
    REQUIRE(mine.shelf.keep(kept_field("Line", 1)).done());
    mine.store->write("skatepark/scenes/line-2.json", skatepark::testing::newer_park("Line 2"));
    mine.look();
    const auto other = mine.shelf.bring(kept_field(" Line ", 2));
    REQUIRE(other.done());
    CHECK(other.name == "Line 3");
    CHECK(other.entry == "skatepark/scenes/line-3.json");
    CHECK(mine.shelf.bring(kept_field("Line", 1)).entry == "skatepark/scenes/line.json");
    CHECK(mine.shelf.bring(kept_field("  ", 3)).name == "Park 1");
    CHECK(mine.shelf.parks().size() == 4);
    mine.store->feels(MoodyStore::Mood::full);
    CHECK_FALSE(mine.shelf.bring(kept_field("New", 3)).done());
    CHECK(mine.shelf.parks().size() == 4);
}

TEST_CASE("The same file opened twice is one park in the list, also when it could not keep its own name") {
    Shelf mine;
    REQUIRE(mine.shelf.keep(kept_field("Line", 1)).done());
    for (const std::string name : {"Line", "", "Plaza"}) {
        CAPTURE(name);
        const auto given = kept_field(name, 2);
        const auto first = mine.shelf.bring(given);
        REQUIRE(first.done());
        const auto kept = mine.names();
        const auto again = mine.shelf.bring(given);
        CHECK(again.entry == first.entry);
        CHECK(again.name == first.name);
        CHECK(mine.names() == kept);
    }
}

TEST_CASE("A park from outside leaves every file alone that its name would also give") {
    Shelf mine;
    REQUIRE(mine.shelf.keep(kept_field("Big line", 1)).done());
    const std::string line = "skatepark/scenes/big-line.json", broken = "skatepark/scenes/big-line-2.json";
    mine.store->write(broken, "{");
    mine.look();
    const auto text = mine.text(line);
    const auto given = mine.shelf.bring(kept_field("BIG LINE!", 2));
    REQUIRE(given.done());
    CHECK(given.name == "BIG LINE!");
    CHECK(given.entry == "skatepark/scenes/big-line-3.json");
    CHECK(mine.text(line) == text);
    CHECK(mine.text(broken) == "{");
    CHECK(mine.shelf.open(given.entry).kept.park == field(2));
}

TEST_CASE(
    "Different parks from outside with one name of the greatest length are all kept under readable names") {
    std::string longest;
    while (longest.size() < kinetra_lab::scene_name_longest)
        longest += "\xE2\x82\xAC";
    REQUIRE(longest.size() == kinetra_lab::scene_name_longest);
    Shelf mine;
    for (int blocks = 0; blocks < 11; ++blocks)
        REQUIRE(mine.shelf.bring(kept_field(longest, blocks)).done());
    const auto names = mine.names();
    REQUIRE(names.size() == 11);
    CHECK(std::set<std::string>(names.begin(), names.end()).size() == 11);
    for (const auto &park : mine.shelf.parks()) {
        CHECK(park.opens());
        CHECK(kinetra_lab::valid_utf8(park.name));
        CHECK(park.name.size() <= kinetra_lab::scene_name_longest);
    }
}
