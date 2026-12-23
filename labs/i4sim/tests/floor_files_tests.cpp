#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/presentation/detail/floor_desk.h"
#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/start_cards.h"
#include "i4sim/testing/failing_store.h"
#include "kinetra_lab/testing/page_storage.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;
using i4sim::testing::FailingStore;
using kinetra_lab::MemoryStore;
using kinetra_lab::testing::FakePageStorage;

namespace {
constexpr FloorTime noon = std::chrono::sys_days{std::chrono::year{2026} / 12 / 23} + std::chrono::hours{12};

Blueprint changed_floor(int cell) {
    auto edit = place_wall(starting_floor("ANY"), cell);
    return std::get<Edit>(std::move(edit)).floor;
}

struct Shelf {
    std::shared_ptr<FailingStore> store = std::make_shared<FailingStore>();
    FloorTime now{noon};
    FloorFiles files{store, [this] { return now; }};

    FloorFile keep() {
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, changed_floor(0)));
        return file;
    }
};
}

TEST_CASE("a saved floor comes back the same, from a page's storage too") {
    const auto page = std::make_shared<FakePageStorage::Keys>();
    for (const bool web : {false, true}) {
        CAPTURE(web);
        std::shared_ptr<kinetra_lab::Store> store = std::make_shared<MemoryStore>();
        if (web)
            store = std::make_shared<kinetra_lab::WebStore>(std::make_unique<FakePageStorage>(page));
        FloorFiles files(store, [] { return noon; });
        CHECK(files.lasting() == web);
        auto file = files.fresh(starting_floor("ANY"));
        CHECK(file.name == "MY FLOOR 1");
        CHECK(files.list().floors.empty());
        const auto floor = changed_floor(0);
        REQUIRE(files.save(file, floor));
        CHECK(file.state == FloorState::saved);
        if (web)
            store = std::make_shared<kinetra_lab::WebStore>(std::make_unique<FakePageStorage>(page));
        const auto listed = FloorFiles(store).list().floors;
        REQUIRE(listed.size() == 1);
        auto expected = floor;
        expected.name = "MY FLOOR 1";
        CHECK(listed[0].floor == expected);
        CHECK(listed[0].changed == noon);
        CHECK(listed[0].entry == "i4sim/floors/my-floor-1.json");
        CHECK(FloorFiles(store).open(listed[0].entry) == expected);
    }
}

TEST_CASE("the floor changed last comes first, with the day it changed") {
    Shelf shelf;
    const auto first = shelf.keep(), second = shelf.keep(), third = shelf.keep();
    CHECK(second.name == "MY FLOOR 2");
    shelf.now = noon + std::chrono::hours{48};
    auto again = second;
    REQUIRE(shelf.files.save(again, changed_floor(6)));
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 3);
    CHECK(listed[0].name == second.name);
    CHECK(changed_text(noon, noon) == "Yours, changed today.");
    CHECK(changed_text(noon, noon + std::chrono::hours{24}) == "Yours, changed yesterday.");
    CHECK(changed_text(noon, noon + std::chrono::hours{72}) == "Yours, changed on 2026-12-23.");
    CHECK(changed_text(std::nullopt, noon) == "Yours.");
}

TEST_CASE("a freed name never takes a file that is there") {
    Shelf shelf;
    auto first = shelf.keep();
    const auto second = shelf.keep();
    REQUIRE_FALSE(shelf.files.rename(first, "LINE A"));
    CHECK(first.entry == "i4sim/floors/my-floor-1.json");
    const auto line = shelf.store->kept.at(first.entry);
    const auto third = shelf.keep();
    CHECK(third.name == "MY FLOOR 3");
    CHECK(third.entry != first.entry);
    CHECK(shelf.store->kept.at(first.entry) == line);
    REQUIRE_FALSE(shelf.files.remove(second));
    CHECK(shelf.keep().name == "MY FLOOR 2");
    CHECK(shelf.store->kept.size() == 3);
}

TEST_CASE("a rename keeps the file and the day, and a refused one changes nothing") {
    Shelf shelf;
    auto file = shelf.keep();
    const auto other = shelf.keep();
    shelf.now = noon + std::chrono::hours{48};
    REQUIRE_FALSE(shelf.files.rename(file, "  Line A "));
    CHECK(file.name == "Line A");
    CHECK(file.changed == noon);
    auto listed = shelf.files.open(file.entry);
    REQUIRE(listed);
    CHECK(listed->name == "Line A");
    const auto before = shelf.store->kept;
    CHECK(shelf.files.rename(file, "   ") == "A floor needs a name");
    CHECK(shelf.files.rename(file, "my floor 2") == "Another floor has that name");
    for (const auto fault : {FailingStore::Fault::full, FailingStore::Fault::throws}) {
        shelf.store->fault = fault;
        CHECK(shelf.files.rename(file, "LINE B").has_value());
        CHECK(file.name == "Line A");
    }
    shelf.store->fault = FailingStore::Fault::none;
    CHECK(shelf.store->kept == before);
    CHECK_FALSE(shelf.files.rename(file, "LINE A"));
    CHECK(file.name == "LINE A");
}

TEST_CASE("a floor is saved only after the store confirmed it, and is kept when it is not") {
    for (const auto &[fault, reason] : {std::pair{FailingStore::Fault::full, "there is no room left"},
                                        std::pair{FailingStore::Fault::throws, "the file cannot be written"},
                                        std::pair{FailingStore::Fault::lost, "there is no room left"}}) {
        CAPTURE(reason);
        Shelf shelf;
        auto file = shelf.keep();
        const auto before = shelf.store->kept;
        shelf.store->fault = fault;
        CHECK_FALSE(shelf.files.save(file, changed_floor(6)));
        CHECK(file.state == FloorState::unsaved);
        CHECK(file.trouble == reason);
        CHECK(shelf.store->kept == before);
        shelf.files.keep_unsaved(file);
        auto listed = shelf.files.list().floors;
        REQUIRE(listed.size() == 1);
        CHECK(listed[0].state == FloorState::unsaved);
        CHECK(listed[0].floor->zones.size() == changed_floor(6).zones.size());
        CHECK(floor_card_text(listed[0], noon) ==
              "Not saved, gone when you leave i4sim: " + std::string(reason) + ".");
        shelf.store->fault = FailingStore::Fault::none;
        listed = shelf.files.list().floors;
        REQUIRE(listed.size() == 1);
        CHECK(listed[0].state == FloorState::saved);
        CHECK(listed[0].name == "MY FLOOR 1");
        CHECK(shelf.store->kept.size() == 1);
    }
}

TEST_CASE("a save that landed while its check failed is still the same floor at the next one") {
    for (const bool fresh : {false, true}) {
        CAPTURE(fresh);
        Shelf shelf;
        auto file = fresh ? shelf.files.fresh(starting_floor("ANY")) : shelf.keep();
        shelf.store->fault = FailingStore::Fault::unread;
        for (const int cell : {6, 28}) {
            CHECK_FALSE(shelf.files.save(file, changed_floor(cell)));
            CHECK(file.state == FloorState::unsaved);
            CHECK(file.trouble == "the file cannot be written");
            CHECK(file.name == "MY FLOOR 1");
            CHECK(shelf.store->kept.size() == 1);
        }
        shelf.files.keep_unsaved(file);
        shelf.store->fault = FailingStore::Fault::none;
        REQUIRE(shelf.files.save(file, changed_floor(0)));
        CHECK(file.name == "MY FLOOR 1");
        CHECK(shelf.store->kept.size() == 1);
        const auto listed = shelf.files.list().floors;
        REQUIRE(listed.size() == 1);
        CHECK(listed[0].floor->zones == changed_floor(0).zones);
    }
}

TEST_CASE("a floor whose save landed unchecked is listed once, and a delete takes it") {
    Shelf shelf;
    auto file = shelf.files.fresh(starting_floor("ANY"));
    shelf.store->fault = FailingStore::Fault::unread;
    REQUIRE_FALSE(shelf.files.save(file, changed_floor(6)));
    shelf.files.keep_unsaved(file);
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].state == FloorState::unsaved);
    shelf.store->fault = FailingStore::Fault::none;
    REQUIRE_FALSE(shelf.files.remove(listed[0]));
    CHECK(shelf.store->kept.empty());
    CHECK(shelf.files.list().floors.empty());
}

TEST_CASE("another window's change after a save that landed unchecked is still theirs") {
    Shelf shelf;
    auto mine = shelf.keep();
    shelf.store->fault = FailingStore::Fault::unread;
    REQUIRE_FALSE(shelf.files.save(mine, changed_floor(6)));
    shelf.store->fault = FailingStore::Fault::none;
    FloorFiles other(shelf.store, [] { return noon; });
    auto theirs = other.list().floors.at(0);
    REQUIRE(other.save(theirs, changed_floor(28)));
    const auto text = shelf.store->kept.at(theirs.entry);
    REQUIRE(shelf.files.save(mine, changed_floor(0)));
    CHECK(mine.name == "MY FLOOR 2");
    CHECK(shelf.store->kept.at(theirs.entry) == text);
}

TEST_CASE("a rename that landed while its check failed does not blame another window") {
    Shelf shelf;
    auto file = shelf.keep();
    shelf.store->fault = FailingStore::Fault::unread;
    CHECK(shelf.files.rename(file, "LINE A") == "Not saved: the file cannot be written");
    CHECK(file.name == "MY FLOOR 1");
    shelf.store->fault = FailingStore::Fault::none;
    SUBCASE("the new name again") {
        CHECK_FALSE(shelf.files.rename(file, "LINE A"));
        CHECK(file.name == "LINE A");
    }
    SUBCASE("back to the old name") {
        CHECK_FALSE(shelf.files.rename(file, "MY FLOOR 1"));
        CHECK(file.name == "MY FLOOR 1");
    }
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].name == file.name);
}

TEST_CASE("after a rename that landed unchecked the old name may be another floor's by now") {
    Shelf shelf;
    auto file = shelf.keep();
    shelf.store->fault = FailingStore::Fault::unread;
    REQUIRE(shelf.files.rename(file, "LINE A"));
    REQUIRE(file.name == "MY FLOOR 1");
    shelf.store->fault = FailingStore::Fault::none;
    FloorFiles other(shelf.store, [] { return noon; });
    auto theirs = other.fresh(starting_floor("ANY"));
    REQUIRE(other.save(theirs, changed_floor(6)));
    REQUIRE_FALSE(other.rename(theirs, "MY FLOOR 1"));
    const auto before = shelf.store->kept;
    SUBCASE("renaming back is refused") {
        for (const std::string_view name : {"MY FLOOR 1", "my floor 1"})
            CHECK(shelf.files.rename(file, name) == "Another floor has that name");
        CHECK(shelf.store->kept == before);
        CHECK_FALSE(shelf.files.rename(file, "LINE A"));
    }
    SUBCASE("a save keeps the name that landed") {
        REQUIRE(shelf.files.save(file, changed_floor(28)));
        CHECK(shelf.store->kept.size() == 2);
        CHECK(shelf.files.open(file.entry)->zones == changed_floor(28).zones);
    }
    CHECK(file.name == "LINE A");
    CHECK(shelf.files.open(file.entry)->name == "LINE A");
    CHECK(shelf.files.open(theirs.entry)->name == "MY FLOOR 1");
}

TEST_CASE(
    "a floor that waits for room after its rename landed unchecked never gets a name that is taken by then") {
    for (const std::string_view taken : {"MY FLOOR 1", "my floor 1"}) {
        CAPTURE(taken);
        Shelf shelf;
        auto file = shelf.keep();
        shelf.store->fault = FailingStore::Fault::unread;
        REQUIRE(shelf.files.rename(file, "LINE A"));
        shelf.store->fault = FailingStore::Fault::full;
        REQUIRE_FALSE(shelf.files.save(file, changed_floor(28)));
        shelf.files.keep_unsaved(file);
        shelf.store->fault = FailingStore::Fault::none;
        FloorFiles other(shelf.store, [] { return noon; });
        auto theirs = other.fresh(starting_floor("ANY"));
        REQUIRE(other.save(theirs, changed_floor(6)));
        REQUIRE_FALSE(other.rename(theirs, taken));
        auto listed = shelf.files.list().floors;
        REQUIRE(listed.size() == 2);
        std::ranges::sort(listed, {}, &FloorFile::name);
        CHECK(listed[0].name == "LINE A");
        CHECK(listed[0].state == FloorState::saved);
        CHECK(listed[0].floor->name == "LINE A");
        CHECK(listed[0].floor->zones == changed_floor(28).zones);
        CHECK(listed[1].name == taken);
        CHECK(listed[1].floor->zones == changed_floor(6).zones);
        CHECK(shelf.store->kept.size() == 2);
    }
}

TEST_CASE("a save after a rename that was called not saved keeps the old name while nobody else has it") {
    Shelf shelf;
    auto file = shelf.keep();
    shelf.store->fault = FailingStore::Fault::unread;
    REQUIRE(shelf.files.rename(file, "LINE A") == "Not saved: the file cannot be written");
    shelf.store->fault = FailingStore::Fault::none;
    REQUIRE(shelf.files.save(file, changed_floor(28)));
    CHECK(file.name == "MY FLOOR 1");
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].name == "MY FLOOR 1");
    CHECK(listed[0].floor->zones == changed_floor(28).zones);
}

TEST_CASE("a floor that could not be saved takes a rename of only the case of its own name") {
    Shelf shelf;
    auto file = shelf.keep();
    REQUIRE_FALSE(shelf.files.rename(file, "caf\u00E9 a"));
    shelf.store->fault = FailingStore::Fault::full;
    REQUIRE_FALSE(shelf.files.save(file, changed_floor(28)));
    shelf.files.keep_unsaved(file);
    shelf.store->fault = FailingStore::Fault::none;
    CHECK_FALSE(shelf.files.rename(file, "CAF\u00C9 A"));
    CHECK(file.name == "CAF\u00C9 A");
}

TEST_CASE("the hundred and first floor is not saved, and none makes room for it") {
    Shelf shelf;
    for (std::size_t i = 0; i < most_kept_floors; ++i)
        shelf.store->kept["i4sim/floors/kept-" + std::to_string(i) + ".json"] = "not a floor";
    const auto before = shelf.store->kept;
    CHECK(shelf.files.full());
    auto file = shelf.files.fresh(starting_floor("ANY"));
    CHECK_FALSE(shelf.files.save(file, changed_floor(0)));
    CHECK(file.trouble == "100 floors is the most");
    CHECK(shelf.store->kept == before);
    shelf.files.keep_unsaved(file);
    CHECK(shelf.files.list().floors.size() == most_kept_floors + 1);
    const FloorFile victim{.entry = "i4sim/floors/kept-7.json", .text = "not a floor"};
    REQUIRE_FALSE(shelf.files.remove(victim));
    shelf.files.list();
    CHECK(shelf.store->kept.contains("i4sim/floors/my-floor-1.json"));
}

TEST_CASE("an unreadable and a newer floor are listed with the reason and never changed") {
    Shelf shelf;
    auto good = shelf.keep();
    const std::string entry = "i4sim/floors/my-floor-2.json", late = "i4sim/floors/my-floor-3.json";
    auto newer = nlohmann::json::parse(shelf.store->kept.at(good.entry));
    newer["version"] = 99;
    shelf.store->kept[entry] = "{ broken";
    shelf.store->kept[late] = newer.dump();
    shelf.store->kept["i4sim/floors/notes.txt"] = "mine";
    const auto before = shelf.store->kept;
    const auto cards = own_cards(shelf.files);
    REQUIRE(cards.size() == 5);
    CHECK(cards[0].kind == StartCardKind::new_floor);
    CHECK(cards[1].kind == StartCardKind::open_file);
    CHECK(cards[2].kind == StartCardKind::own);
    for (std::size_t i = 3; i < 5; ++i) {
        CHECK(cards[i].kind == StartCardKind::broken);
        CHECK(cards[i].text.find(cards[i].floor->entry) != std::string::npos);
        const bool is_late = cards[i].floor->entry == late;
        CHECK((cards[i].floor->state == FloorState::newer) == is_late);
        CHECK((cards[i].text.find("newer Kinetra-Lab") != std::string::npos) == is_late);
    }
    CHECK(shelf.store->kept == before);
    CHECK(shelf.keep().name == "MY FLOOR 4");
    CHECK(shelf.store->kept.at(entry) == before.at(entry));
    CHECK(shelf.store->kept.at(late) == before.at(late));
}

TEST_CASE("a floor too small to draw has a card without a picture, and the floor beside it keeps its own") {
    Shelf shelf;
    const auto good = shelf.keep();
    auto speck = nlohmann::json::parse(shelf.store->kept.at(good.entry));
    auto &floor = speck.at("data").at("blueprint");
    floor["dimension"] = floor["cellSize"] = {{"X", 1e-37}, {"Y", 1e-37}};
    floor["producers"] = floor["movers"] = floor["forbiddenZones"] = nlohmann::json::array();
    shelf.store->kept["i4sim/floors/speck.json"] = speck.dump();
    const auto cards = own_cards(shelf.files);
    REQUIRE(cards.size() == 3);
    for (const auto &card : cards) {
        CAPTURE(card.text);
        CHECK(card.kind != StartCardKind::broken);
        CHECK((card.picture == nullptr) == (card.floor && card.floor->entry == "i4sim/floors/speck.json"));
    }
}

TEST_CASE("a floor that changed in another window is not written over") {
    Shelf shelf;
    auto mine = shelf.keep();
    FloorFiles other(shelf.store, [] { return noon; });
    auto theirs = other.list().floors.at(0);
    REQUIRE(other.save(theirs, changed_floor(28)));
    const auto text = shelf.store->kept.at(theirs.entry);
    CHECK(shelf.files.rename(mine, "LINE A") == "It changed in another window");
    CHECK(shelf.files.remove(mine) == "It changed in another window");
    REQUIRE(shelf.files.save(mine, changed_floor(6)));
    CHECK(mine.name == "MY FLOOR 2");
    CHECK(shelf.store->kept.at(theirs.entry) == text);
    CHECK(shelf.store->kept.size() == 2);
}

TEST_CASE("deleting a floor that could not be saved leaves another window's floor alone") {
    Shelf shelf;
    auto mine = shelf.keep();
    FloorFiles other(shelf.store, [] { return noon; });
    auto theirs = other.list().floors.at(0);
    REQUIRE(other.save(theirs, changed_floor(28)));
    const auto kept = shelf.store->kept;
    shelf.store->fault = FailingStore::Fault::full;
    REQUIRE_FALSE(shelf.files.save(mine, changed_floor(6)));
    shelf.files.keep_unsaved(mine);
    REQUIRE_FALSE(shelf.files.remove(mine));
    CHECK(shelf.store->kept == kept);
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].floor == theirs.floor);
}

TEST_CASE("a delete takes one floor, and says so when it could not") {
    Shelf shelf;
    const auto first = shelf.keep(), second = shelf.keep();
    for (const auto fault : {FailingStore::Fault::throws, FailingStore::Fault::lost}) {
        shelf.store->fault = fault;
        CHECK(shelf.files.remove(first) == "It could not be deleted");
    }
    shelf.store->fault = FailingStore::Fault::none;
    REQUIRE_FALSE(shelf.files.remove(first));
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].name == second.name);
}

TEST_CASE("a folder that cannot be listed is said on a card, and nothing is written") {
    Shelf shelf;
    shelf.keep();
    const auto before = shelf.store->kept;
    shelf.store->fault = FailingStore::Fault::unlisted;
    const auto cards = own_cards(shelf.files);
    REQUIRE(cards.size() == 3);
    CHECK(cards[2].kind == StartCardKind::broken);
    CHECK(cards[2].text == "Your floors cannot be listed: no access");
    auto file = shelf.files.fresh(starting_floor("ANY"));
    CHECK_FALSE(shelf.files.save(file, changed_floor(0)));
    CHECK(shelf.store->kept == before);
}

TEST_CASE("every new floor that could not be saved stays in the list, whatever the store refuses") {
    for (const auto fault :
         {FailingStore::Fault::full, FailingStore::Fault::throws, FailingStore::Fault::unlisted}) {
        CAPTURE(int(fault));
        Shelf shelf;
        shelf.store->fault = fault;
        for (const int cell : {0, 6}) {
            auto file = shelf.files.fresh(starting_floor("ANY"));
            REQUIRE_FALSE(shelf.files.save(file, changed_floor(cell)));
            shelf.files.keep_unsaved(file);
        }
        CHECK(shelf.files.list().floors.size() == 2);
        shelf.store->fault = FailingStore::Fault::none;
        const auto saved = shelf.files.list().floors;
        REQUIRE(saved.size() == 2);
        CHECK(saved[0].state == FloorState::saved);
        CHECK(saved[1].state == FloorState::saved);
        CHECK(saved[0].name != saved[1].name);
        CHECK(saved[0].floor->zones != saved[1].floor->zones);
    }
}

TEST_CASE("another window's floor with the same name never takes your unsaved floor along") {
    for (const bool deletes : {false, true}) {
        CAPTURE(deletes);
        const auto store = std::make_shared<FailingStore>();
        FloorDesk desk(store, [] { return noon; });
        auto mine = desk.files().fresh(starting_floor("ANY"));
        FloorFiles other(store, [] { return noon; });
        auto theirs = other.fresh(starting_floor("ANY"));
        REQUIRE(other.save(theirs, changed_floor(28)));
        REQUIRE(theirs.name == mine.name);
        store->fault = FailingStore::Fault::full;
        REQUIRE_FALSE(desk.files().save(mine, changed_floor(6)));
        desk.files().keep_unsaved(mine);
        REQUIRE(desk.files().list().floors.size() == 2);
        if (deletes) {
            REQUIRE_FALSE(desk.files().remove(theirs));
        } else {
            std::optional<FloorEditor> editor;
            desk.open_own(editor, theirs);
            desk.put_away(*editor);
        }
        const auto listed = desk.files().list().floors;
        CHECK(std::ranges::count_if(listed, [&mine](const FloorFile &file) {
                  return file.state == FloorState::unsaved && file.floor == mine.floor;
              }) == 1);
    }
}

TEST_CASE("at a hundred floors both your unsaved version and the other window's floor are listed") {
    Shelf shelf;
    auto mine = shelf.keep();
    for (std::size_t i = 1; i < most_kept_floors; ++i)
        shelf.store->kept["i4sim/floors/kept-" + std::to_string(i) + ".json"] = "not a floor";
    FloorFiles other(shelf.store, [] { return noon; });
    auto theirs = other.list().floors.at(0);
    REQUIRE(theirs.entry == mine.entry);
    REQUIRE(other.save(theirs, changed_floor(28)));
    REQUIRE_FALSE(shelf.files.save(mine, changed_floor(6)));
    shelf.files.keep_unsaved(mine);
    CHECK(shelf.store->kept.at(theirs.entry) == theirs.text);
    const auto listed = shelf.files.list().floors;
    const auto lists = [&listed](const FloorFile &wanted) {
        return std::ranges::count(listed, wanted.floor, &FloorFile::floor) == 1;
    };
    CHECK(lists(mine));
    CHECK(lists(theirs));
}

TEST_CASE("the last floor that room was found for makes NEW FLOOR say that there is no more") {
    Shelf shelf;
    for (std::size_t i = 1; i < most_kept_floors; ++i)
        shelf.store->kept["i4sim/floors/kept-" + std::to_string(i) + ".json"] = "not a floor";
    CHECK(own_cards(shelf.files).at(0).text == "Start from a small floor that already runs.");
    auto file = shelf.files.fresh(starting_floor("ANY"));
    shelf.store->fault = FailingStore::Fault::full;
    REQUIRE_FALSE(shelf.files.save(file, changed_floor(0)));
    shelf.files.keep_unsaved(file);
    shelf.store->fault = FailingStore::Fault::none;
    const auto cards = own_cards(shelf.files);
    REQUIRE(shelf.store->kept.size() == most_kept_floors);
    CHECK(cards.at(0).text == "You have 100 floors, the most there can be: a new one is not saved.");
}

TEST_CASE("a floor of yours is still saved when there are a hundred") {
    Shelf shelf;
    auto mine = shelf.keep();
    for (std::size_t i = 1; i < most_kept_floors; ++i)
        shelf.store->kept["i4sim/floors/kept-" + std::to_string(i) + ".json"] = "not a floor";
    REQUIRE(shelf.files.full());
    CHECK(shelf.files.save(mine, changed_floor(6)));
    CHECK(shelf.files.open(mine.entry)->zones == changed_floor(6).zones);
    CHECK_FALSE(shelf.files.rename(mine, "LINE A"));
    CHECK(shelf.store->kept.size() == most_kept_floors);
}

TEST_CASE("the unsaved floor changed last comes first too") {
    Shelf shelf;
    shelf.store->fault = FailingStore::Fault::full;
    std::vector<std::string> names;
    for (const int cell : {0, 6, 28}) {
        auto file = shelf.files.fresh(starting_floor("ANY"));
        REQUIRE_FALSE(shelf.files.save(file, changed_floor(cell)));
        shelf.files.keep_unsaved(file);
        names.insert(names.begin(), file.name);
        shelf.now += std::chrono::hours{1};
    }
    std::vector<std::string> listed;
    for (const auto &file : shelf.files.list().floors)
        listed.push_back(file.name);
    CHECK(listed == names);
}

TEST_CASE("a name is taken without regard to case, with accents too") {
    Shelf shelf;
    auto first = shelf.keep(), second = shelf.keep();
    REQUIRE_FALSE(shelf.files.rename(first, "ÉTAGE"));
    CHECK(shelf.files.open(first.entry)->name == "ÉTAGE");
    CHECK(shelf.files.rename(second, "Étage") == "Another floor has that name");
    CHECK(shelf.files.rename(second, "étage") == "Another floor has that name");
    CHECK(second.name == "MY FLOOR 2");
}

TEST_CASE("signs that only look alike are two names") {
    Shelf shelf;
    auto first = shelf.keep(), second = shelf.keep();
    REQUIRE_FALSE(shelf.files.rename(first, "3 × 4"));
    CHECK_FALSE(shelf.files.rename(second, "3 ÷ 4"));
    CHECK(shelf.files.rename(first, "3 ÷ 4") == "Another floor has that name");
    CHECK(shelf.files.rename(first, "MY FLOOR") == std::nullopt);
    CHECK(shelf.files.rename(second, "MY FLOORÀ") == std::nullopt);
}

TEST_CASE("floors that wait for room keep their day, their order and their own names") {
    Shelf shelf;
    std::vector<FloorFile> mine;
    shelf.store->fault = FailingStore::Fault::full;
    for (const int cell : {0, 6}) {
        mine.push_back(shelf.files.fresh(starting_floor("ANY")));
        REQUIRE_FALSE(shelf.files.save(mine.back(), changed_floor(cell)));
        shelf.files.keep_unsaved(mine.back());
        shelf.now += std::chrono::hours{1};
    }
    for (int again = 0; again < 3; ++again) {
        shelf.now += std::chrono::hours{24};
        const auto listed = shelf.files.list().floors;
        REQUIRE(listed.size() == 2);
        CHECK(listed[0].name == "MY FLOOR 2");
        CHECK(listed[1].name == "MY FLOOR 1");
        CHECK(listed[1].changed == noon);
    }
    shelf.store->fault = FailingStore::Fault::none;
    FloorFiles other(shelf.store, [] { return noon; });
    auto theirs = other.fresh(starting_floor("ANY"));
    REQUIRE(other.save(theirs, changed_floor(28)));
    REQUIRE(theirs.name == "MY FLOOR 1");
    const auto listed = shelf.files.list().floors;
    REQUIRE(listed.size() == 3);
    const auto at = [&listed](std::string_view name) {
        const auto found = std::ranges::find(listed, name, &FloorFile::name);
        REQUIRE(found != listed.end());
        return *found;
    };
    CHECK(at("MY FLOOR 1").text == theirs.text);
    CHECK(at("MY FLOOR 2").floor->zones == mine[1].floor->zones);
    CHECK(at("MY FLOOR 3").floor->zones == mine[0].floor->zones);
    CHECK(at("MY FLOOR 2").changed == noon + std::chrono::hours{1});
    CHECK(at("MY FLOOR 3").changed == noon);
}

TEST_CASE("your unsaved version stays, whatever you do with the other window's version of that floor") {
    enum class Deed { open, rename, remove, theirs_removed };
    for (const auto deed : {Deed::open, Deed::rename, Deed::remove, Deed::theirs_removed}) {
        CAPTURE(int(deed));
        const auto store = std::make_shared<FailingStore>();
        FloorDesk desk(store, [] { return noon; });
        auto mine = desk.files().fresh(starting_floor("ANY"));
        REQUIRE(desk.files().save(mine, changed_floor(0)));
        FloorFiles other(store, [] { return noon; });
        auto theirs = other.list().floors.at(0);
        REQUIRE(other.save(theirs, changed_floor(28)));
        store->fault = FailingStore::Fault::full;
        REQUIRE_FALSE(desk.files().save(mine, changed_floor(6)));
        desk.files().keep_unsaved(mine);
        REQUIRE(desk.files().list().floors.size() == 2);
        std::optional<FloorEditor> editor;
        switch (deed) {
        case Deed::open:
            desk.open_own(editor, theirs);
            desk.put_away(*editor);
            break;
        case Deed::rename:
            store->fault = FailingStore::Fault::none;
            REQUIRE_FALSE(desk.files().rename(theirs, "LINE A"));
            store->fault = FailingStore::Fault::full;
            break;
        case Deed::remove:
            REQUIRE_FALSE(desk.files().remove(theirs));
            break;
        case Deed::theirs_removed:
            REQUIRE_FALSE(other.remove(theirs));
            break;
        }
        const auto kept = [&desk](FloorState state) {
            return std::ranges::count_if(desk.files().list().floors, [state](const FloorFile &file) {
                return file.state == state && file.floor->zones == changed_floor(6).zones;
            });
        };
        CHECK(kept(FloorState::unsaved) == 1);
        store->fault = FailingStore::Fault::none;
        CHECK(kept(FloorState::saved) == 1);
    }
}

TEST_CASE("an unsaved floor holds its name, and a delete takes that one alone") {
    Shelf shelf;
    auto saved = shelf.keep();
    shelf.store->fault = FailingStore::Fault::full;
    std::vector<FloorFile> mine;
    for (const int cell : {0, 6, 28}) {
        mine.push_back(shelf.files.fresh(starting_floor("ANY")));
        REQUIRE_FALSE(shelf.files.save(mine.back(), changed_floor(cell)));
        shelf.files.keep_unsaved(mine.back());
    }
    CHECK(shelf.files.rename(saved, "my floor 3") == "Another floor has that name");
    REQUIRE_FALSE(shelf.files.remove(mine[1]));
    std::vector<std::string> names;
    for (const auto &file : shelf.files.list().floors)
        names.push_back(file.name);
    CHECK(names == std::vector<std::string>{"MY FLOOR 4", "MY FLOOR 2", "MY FLOOR 1"});
}

TEST_CASE("a copy of every shipped floor is saved and comes back the same") {
    Shelf shelf;
    std::size_t copies = 0;
    for (const auto &card : catalog_cards(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR)) {
        CAPTURE(card.name);
        const auto opened = open_floor(load_blueprint(card.path));
        if (!std::holds_alternative<Edit>(opened))
            continue;
        auto expected = std::get<Edit>(opened).floor;
        auto file = shelf.files.fresh(expected);
        REQUIRE(shelf.files.save(file, expected));
        expected.name = file.name;
        CHECK(shelf.files.open(file.entry) == expected);
        ++copies;
    }
    CHECK(copies > 0);
    CHECK(shelf.store->kept.size() == copies);
}

TEST_CASE("a data folder keeps a floor for the next start, and a blocked one keeps nothing back") {
    const auto root = std::filesystem::temp_directory_path() / "kinetra_i4sim_floor_files_tests";
    std::filesystem::remove_all(root);
    const auto floors = [&root] {
        return FloorFiles(std::make_shared<kinetra_lab::FolderStore>(root), [] { return noon; });
    };
    {
        auto files = floors();
        CHECK(files.lasting());
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, changed_floor(0)));
        REQUIRE_FALSE(files.rename(file, "LINE A"));
    }
    CHECK(std::filesystem::is_regular_file(root / "i4sim" / "floors" / "my-floor-1.json"));
    const auto next = floors().list().floors;
    REQUIRE(next.size() == 1);
    CHECK(next[0].name == "LINE A");
    CHECK(next[0].floor->zones == changed_floor(0).zones);
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    std::ofstream(root / "i4sim") << "a file where the folder belongs";
    auto files = floors();
    auto file = files.fresh(starting_floor("ANY"));
    CHECK_FALSE(files.save(file, changed_floor(0)));
    CHECK(file.trouble == "the file cannot be written");
    files.keep_unsaved(file);
    CHECK(files.list().floors.size() == 1);
    std::filesystem::remove_all(root);
    CHECK(files.list().floors.at(0).state == FloorState::saved);
    std::filesystem::remove_all(root);
}
