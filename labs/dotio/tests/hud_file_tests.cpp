// Dotio's saved HUD places (dotio/presentation/hud_file.h, SMB-M87/Kinetra-Lab#943): every field
// round-trips through a memory and a folder store, no file gives the automatic places, a broken
// file is set aside, a newer build's is kept, and nothing is read or written when the run's
// saved settings leave the places out.
#include "dotio/presentation/hud_file.h"

#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

namespace fs = std::filesystem;
using kinetra::ui::Anchor;
using kinetra::ui::Placement;

/// Places with every field away from its default.
dotio::HudPlaces moved() {
    dotio::HudPlaces places;
    places.map = {Placement{Anchor::bottom_left, {12.5f, -30}}, 0.7f};
    places.map_minimized = true;
    places.bars = {Placement{Anchor::top_right, {-8, 40.25f}}, 0.3f};
    return places;
}

/// A folder of its own for one test, removed at the end.
struct Folder {
    fs::path path =
        fs::temp_directory_path() /
        ("dotio_hud_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

std::string file(const std::string &data, int version = 1) {
    return R"({"format":"dotio.hud","version":)" + std::to_string(version) + R"(,"data":)" + data + "}";
}

} // namespace

TEST_CASE("Dotio's HUD places survive a write and a read in a memory and a folder store") {
    Folder folder;
    kinetra_lab::MemoryStore memory;
    kinetra_lab::FolderStore files(folder.path);
    for (kinetra_lab::Store *store :
         {static_cast<kinetra_lab::Store *>(&memory), static_cast<kinetra_lab::Store *>(&files)}) {
        CHECK(dotio::saved_hud(*store) == dotio::HudPlaces{});
        // The automatic places need no file.
        CHECK_FALSE(dotio::save_hud(*store, {}));
        CHECK_FALSE(store->read(dotio::hud_entry));

        CHECK(dotio::save_hud(*store, moved()));
        CHECK(dotio::saved_hud(*store) == moved());
        CHECK_FALSE(dotio::save_hud(*store, moved()));

        // Each field on its own.
        auto places = moved();
        places.map.placement.reset();
        CHECK(dotio::save_hud(*store, places));
        CHECK(dotio::saved_hud(*store) == places);
        places.map_minimized = false;
        places.bars.opacity = 1;
        CHECK(dotio::save_hud(*store, places));
        CHECK(dotio::saved_hud(*store) == places);
        for (std::size_t anchor = 0; anchor < kinetra::ui::anchor_count; ++anchor) {
            places.bars.placement = Placement{static_cast<Anchor>(anchor), {1, 2}};
            CHECK(dotio::save_hud(*store, places));
            CHECK(dotio::saved_hud(*store) == places);
        }

        // RESET's automatic places are written over moved ones.
        CHECK(dotio::save_hud(*store, {}));
        CHECK(dotio::saved_hud(*store) == dotio::HudPlaces{});
    }
}

TEST_CASE("an opacity outside 0.3 to 1 is not saved") {
    kinetra_lab::MemoryStore store;
    for (const float opacity : {0.2f, 1.1f, -1.f}) {
        CAPTURE(opacity);
        auto places = moved();
        places.map.opacity = opacity;
        CHECK_THROWS_AS(dotio::save_hud(store, places), std::invalid_argument);
        places = moved();
        places.bars.opacity = opacity;
        CHECK_THROWS_AS(dotio::save_hud(store, places), std::invalid_argument);
    }
    CHECK_FALSE(store.read(dotio::hud_entry));
}

TEST_CASE("Dotio's HUD places left out of the saved settings are neither read nor written") {
    const auto without = kinetra_lab::saved_settings.without(kinetra_lab::SavedSetting::dotio_hud);
    kinetra_lab::MemoryStore store;
    CHECK_FALSE(dotio::save_hud(store, moved(), without));
    CHECK_FALSE(store.read(dotio::hud_entry));
    REQUIRE(dotio::save_hud(store, moved()));
    CHECK(dotio::saved_hud(store, without) == dotio::HudPlaces{});
    CHECK(dotio::saved_hud(store) == moved());
}

TEST_CASE("a broken HUD file of Dotio is set aside, and a newer build's is kept") {
    for (const std::string data :
         {R"({"map":{"opacity":0.1}})", R"({"map":{"opacity":"half"}})",
          R"({"bars":{"anchor":"middle","offset":[0,0]}})", R"({"bars":{"anchor":"top"}})",
          R"({"bars":{"offset":[1,2]}})", R"({"map":{"anchor":"top","offset":[1]}})",
          R"({"map":{"minimized":1}})", R"({"map":[]})", R"(["map"])", R"("map")"}) {
        CAPTURE(data);
        kinetra_lab::MemoryStore broken;
        REQUIRE(broken.write(dotio::hud_entry, file(data)));
        CHECK(dotio::saved_hud(broken) == dotio::HudPlaces{});
        CHECK(broken.read("dotio/hud.json.unreadable"));
        CHECK_FALSE(broken.read(dotio::hud_entry));
        CHECK(dotio::save_hud(broken, moved()));
        CHECK(dotio::saved_hud(broken) == moved());
    }

    // Fields it does not hold keep their defaults.
    kinetra_lab::MemoryStore partial;
    REQUIRE(partial.write(dotio::hud_entry, file(R"({"map":{"minimized":true}})")));
    dotio::HudPlaces minimized;
    minimized.map_minimized = true;
    CHECK(dotio::saved_hud(partial) == minimized);

    kinetra_lab::MemoryStore newer;
    const std::string text = file(R"({"map":{"minimized":true}})", 2);
    REQUIRE(newer.write(dotio::hud_entry, text));
    CHECK(dotio::saved_hud(newer) == dotio::HudPlaces{});
    CHECK_FALSE(dotio::save_hud(newer, moved()));
    CHECK(newer.read(dotio::hud_entry) == text);
}

// Tester's cases (SMB-M87/Kinetra-Lab#982): the file format a player's saved places are kept in.

TEST_CASE("a dotio.hud version 1 file written as hud_format() describes it is read back") {
    // A file as the documented format says, by hand: each anchor by its name, offsets in panel
    // pixels. A renamed anchor or field would lose every player's saved places.
    constexpr std::array<std::string_view, kinetra::ui::anchor_count> names{
        "top_left", "top", "top_right", "left", "center", "right", "bottom_left", "bottom", "bottom_right"};
    for (std::size_t anchor = 0; anchor < names.size(); ++anchor) {
        CAPTURE(names[anchor]);
        kinetra_lab::MemoryStore store;
        REQUIRE(store.write(dotio::hud_entry, file(R"({"map":{"opacity":0.5,"minimized":true,"anchor":")" +
                                                   std::string(names[anchor]) +
                                                   R"(","offset":[-12,34]},"bars":{"opacity":1}})")));
        dotio::HudPlaces expected;
        expected.map = {Placement{static_cast<Anchor>(anchor), {-12, 34}}, 0.5f};
        expected.map_minimized = true;
        CHECK(dotio::saved_hud(store) == expected);
        CHECK_FALSE(store.read("dotio/hud.json.unreadable"));
    }
}

TEST_CASE("Dotio's HUD file is written as dotio.hud version 1 with the anchor's name") {
    kinetra_lab::MemoryStore store;
    REQUIRE(dotio::save_hud(store, moved()));
    const auto text = store.read(dotio::hud_entry);
    REQUIRE(text.has_value());
    const auto json = nlohmann::json::parse(*text);
    CHECK(json.at("format") == "dotio.hud");
    CHECK(json.at("version") == 1);
    const auto &data = json.at("data");
    CHECK(data.at("map").at("anchor") == "bottom_left");
    CHECK(data.at("map").at("offset") == nlohmann::json::array({12.5, -30}));
    CHECK(data.at("map").at("minimized") == true);
    CHECK(data.at("bars").at("anchor") == "top_right");
    CHECK(data.at("bars").at("opacity").get<float>() == doctest::Approx(0.3f));
}

TEST_CASE("a saved opacity is read from 0.3 to 1 and a file outside that range is set aside") {
    for (const float opacity : {0.3f, 1.f}) {
        CAPTURE(opacity);
        kinetra_lab::MemoryStore store;
        REQUIRE(store.write(dotio::hud_entry,
                            file(R"({"map":{"opacity":)" + nlohmann::json(opacity).dump() +
                                 R"(},"bars":{"opacity":)" + nlohmann::json(opacity).dump() + "}}")));
        const auto places = dotio::saved_hud(store);
        CHECK(places.map.opacity == doctest::Approx(opacity));
        CHECK(places.bars.opacity == doctest::Approx(opacity));
        CHECK_FALSE(store.read("dotio/hud.json.unreadable"));
    }
    for (const std::string data : {R"({"bars":{"opacity":1.5}})", R"({"bars":{"opacity":0.29}})"}) {
        CAPTURE(data);
        kinetra_lab::MemoryStore store;
        REQUIRE(store.write(dotio::hud_entry, file(data)));
        CHECK(dotio::saved_hud(store) == dotio::HudPlaces{});
        CHECK(store.read("dotio/hud.json.unreadable"));
    }
}

TEST_CASE("a broken HUD file is left where it is when the saved settings leave the places out") {
    const auto without = kinetra_lab::saved_settings.without(kinetra_lab::SavedSetting::dotio_hud);
    kinetra_lab::MemoryStore store;
    const std::string broken = file(R"({"map":[]})");
    REQUIRE(store.write(dotio::hud_entry, broken));
    CHECK(dotio::saved_hud(store, without) == dotio::HudPlaces{});
    CHECK(store.read(dotio::hud_entry) == broken);
    CHECK_FALSE(store.read("dotio/hud.json.unreadable"));
}
