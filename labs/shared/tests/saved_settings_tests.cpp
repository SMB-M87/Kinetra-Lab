#include "kinetra_lab/saved_settings.h"

#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <string>
#include <utility>

namespace {

using kinetra_lab::Document;
using kinetra_lab::SavedSetting;
using kinetra_lab::Settings;

const Settings defaults{.calm = false, .sound_on = true, .volume = 0.3f};

std::string file_of(const std::string &data, int version = 1) {
    return R"({"format":"kinetra-lab.settings","version":)" + std::to_string(version) + R"(,"data":)" + data +
           "}";
}

}

TEST_CASE("the list names the settings of decision O3, Dotio's HUD places and each lab's view") {
    CHECK(kinetra_lab::saved_settings == kinetra_lab::SavedSet{SavedSetting::calm_mode, SavedSetting::sound,
                                                               SavedSetting::dotio_difficulty,
                                                               SavedSetting::dotio_hud, SavedSetting::view});
    for (const auto setting : {SavedSetting::calm_mode, SavedSetting::sound, SavedSetting::dotio_difficulty,
                               SavedSetting::dotio_hud, SavedSetting::view}) {
        CHECK(kinetra_lab::saved(setting));
        CHECK_FALSE(kinetra_lab::saved_settings.without(setting).has(setting));
    }
    CHECK_FALSE(kinetra_lab::SavedSet{}.has(SavedSetting::calm_mode));
    CHECK(kinetra_lab::settings_format().format() == "kinetra-lab.settings");
    CHECK(kinetra_lab::settings_format().version() == 1);
}

TEST_CASE("the settings survive a write and a read") {
    kinetra_lab::MemoryStore store;
    Settings settings{.calm = true, .sound_on = false, .volume = 0.5f};
    REQUIRE(kinetra_lab::save_settings(store, settings));

    const auto data = kinetra_lab::settings_data(settings);
    CHECK(data["calm_mode"] == true);
    CHECK(data["sound"]["on"] == false);
    CHECK(data.size() == 2);

    const auto loaded = kinetra_lab::load_settings(store, defaults);
    CHECK(loaded.status == Document::Read::read);
    CHECK(loaded.settings == settings);
}

TEST_CASE("each lab's view survives a write and a read, under the name its row shows") {
    kinetra_lab::MemoryStore store;
    Settings settings{.calm = true, .sound_on = false, .volume = 0.5f};
    settings.views = {{"demo", kinetra::ViewMode::perspective},
                      {"dotio", kinetra::ViewMode::flat},
                      {"i4sim", kinetra::ViewMode::angled}};
    REQUIRE(kinetra_lab::save_settings(store, settings));
    CHECK(kinetra_lab::settings_data(settings)["views"] ==
          nlohmann::json{{"demo", "3D"}, {"dotio", "2D"}, {"i4sim", "2.5D"}});
    CHECK(kinetra_lab::load_settings(store, defaults).settings == settings);
}

TEST_CASE("a file without views, or with damaged ones, leaves out what it cannot read and keeps the rest") {
    for (const auto &[views, demo] :
         {std::pair{std::string(), false}, std::pair{std::string(R"(,"views":null)"), false},
          std::pair{std::string(R"(,"views":["3D"])"), false},
          std::pair{std::string(R"(,"views":{"demo":"4D"})"), false},
          std::pair{std::string(R"(,"views":{"demo":3})"), false},
          std::pair{std::string(R"(,"views":{"demo":"3D","dotio":"","i4sim":{}})"), true}}) {
        CAPTURE(views);
        kinetra_lab::MemoryStore store;
        REQUIRE(store.write(kinetra_lab::settings_entry,
                            file_of(R"({"calm_mode":true,"sound":{"on":false,"volume":0.5})" + views + "}")));
        const auto loaded = kinetra_lab::load_settings(store, defaults);
        CHECK(loaded.status == Document::Read::read);
        CHECK(loaded.settings.calm);
        CHECK(loaded.settings.volume == 0.5f);
        CHECK(loaded.settings.views.size() == (demo ? 1 : 0));
        CHECK(loaded.settings.views.contains("demo") == demo);
    }
}

TEST_CASE("no file, or a file without a value, keeps the fallback's") {
    kinetra_lab::MemoryStore store;
    const auto fresh = kinetra_lab::load_settings(store, defaults);
    CHECK(fresh.status == Document::Read::fresh);
    CHECK(fresh.settings == defaults);

    REQUIRE(store.write(kinetra_lab::settings_entry, file_of(R"({"sound":{"on":false}})")));
    const auto partial = kinetra_lab::load_settings(store, defaults);
    CHECK(partial.status == Document::Read::read);
    CHECK_FALSE(partial.settings.sound_on);
    CHECK(partial.settings.volume == defaults.volume);
    CHECK(partial.settings.calm == defaults.calm);
}

TEST_CASE(
    "an earlier build's guides, its tours and hints, are ignored, even ones that would not decode (#938)") {
    for (const std::string guides : {R"({"demo":{"tour_seen":true,"hints_gone":["move","zoom"]}})",
                                     R"({"demo":{"hints_gone":[1]}})", R"([])"}) {
        CAPTURE(guides);
        kinetra_lab::MemoryStore store;
        REQUIRE(store.write(
            kinetra_lab::settings_entry,
            file_of(R"({"calm_mode":true,"sound":{"on":false,"volume":0.5},"guides":)" + guides + "}")));
        const auto loaded = kinetra_lab::load_settings(store, defaults);
        CHECK(loaded.status == Document::Read::read);
        CHECK(loaded.settings == Settings{.calm = true, .sound_on = false, .volume = 0.5f});
        REQUIRE(kinetra_lab::save_settings(store, loaded.settings));
        const auto written = nlohmann::json::parse(*store.read(kinetra_lab::settings_entry));
        CHECK(written.at("version") == 1);
        CHECK_FALSE(written.at("data").contains("guides"));
    }
}

TEST_CASE("a settings file that does not decode gives the fallback and is set aside") {
    for (const std::string data :
         {R"({"calm_mode":"yes"})", R"({"sound":{"volume":2}})", R"({"sound":{"on":1}})", R"([])"}) {
        CAPTURE(data);
        kinetra_lab::MemoryStore store;
        REQUIRE(store.write(kinetra_lab::settings_entry, file_of(data)));
        const auto loaded = kinetra_lab::load_settings(store, defaults);
        CHECK(loaded.status == Document::Read::unreadable);
        CHECK(loaded.settings == defaults);
        CHECK_FALSE(store.read(kinetra_lab::settings_entry));
        CHECK(store.read("settings.json.unreadable"));
        CHECK(kinetra_lab::save_settings(store, Settings{.calm = true}));
        CHECK(kinetra_lab::load_settings(store, defaults).settings.calm);
    }
    kinetra_lab::MemoryStore truncated;
    REQUIRE(truncated.write(kinetra_lab::settings_entry, R"({"format":"kinetra-lab.settings","vers)"));
    CHECK(kinetra_lab::load_settings(truncated, defaults).status == Document::Read::unreadable);
    CHECK(truncated.read("settings.json.unreadable"));
}

TEST_CASE("a newer build's settings file gives the fallback and is never written over") {
    kinetra_lab::MemoryStore store;
    const auto newer = file_of(R"({"calm_mode":true})", 2);
    REQUIRE(store.write(kinetra_lab::settings_entry, newer));
    const auto loaded = kinetra_lab::load_settings(store, defaults);
    CHECK(loaded.status == Document::Read::newer);
    CHECK(loaded.settings == defaults);
    CHECK_FALSE(kinetra_lab::save_settings(store, Settings{.calm = true}));
    CHECK(store.read(kinetra_lab::settings_entry) == newer);
}

TEST_CASE("a setting left out of the set is neither written nor read") {
    Settings settings{.calm = true, .sound_on = false, .volume = 0.5f};
    kinetra_lab::MemoryStore store;
    REQUIRE(kinetra_lab::save_settings(store, settings));

    SUBCASE("calm mode") {
        const auto which = kinetra_lab::saved_settings.without(SavedSetting::calm_mode);
        CHECK_FALSE(kinetra_lab::settings_data(settings, which).contains("calm_mode"));
        const auto loaded = kinetra_lab::load_settings(store, defaults, which).settings;
        CHECK_FALSE(loaded.calm);
        CHECK_FALSE(loaded.sound_on);
    }
    SUBCASE("sound") {
        const auto which = kinetra_lab::saved_settings.without(SavedSetting::sound);
        CHECK_FALSE(kinetra_lab::settings_data(settings, which).contains("sound"));
        const auto loaded = kinetra_lab::load_settings(store, defaults, which).settings;
        CHECK(loaded.sound_on);
        CHECK(loaded.volume == defaults.volume);
        CHECK(loaded.calm);
    }
    SUBCASE("every one") {
        const kinetra_lab::SavedSet none;
        CHECK(kinetra_lab::settings_data(settings, none).empty());
        CHECK(kinetra_lab::load_settings(store, defaults, none).settings == defaults);
    }
}
