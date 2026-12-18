// The settings file of a run (kinetra_lab/saved_settings.h): the list of what is saved, a round
// trip through a store, missing values kept from the fallback, an earlier build's guides
// ignored, broken files set aside and a newer build's file kept. When the guide writes it is tested with
// the guide, in guide_tests.cpp; a restart through files, in the launcher's menu_tests.cpp.
#include "kinetra_lab/saved_settings.h"

#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <string>

namespace {

using kinetra_lab::Document;
using kinetra_lab::SavedSetting;
using kinetra_lab::Settings;

/// Kinetra's defaults, as the run's settings pass them (kinetra_lab::RunSettings).
const Settings defaults{.calm = false, .sound_on = true, .volume = 0.3f};

/// `data` as a settings file of `version`.
std::string file_of(const std::string &data, int version = 1) {
    return R"({"format":"kinetra-lab.settings","version":)" + std::to_string(version) + R"(,"data":)" + data +
           "}";
}

} // namespace

TEST_CASE("the list names the settings of decision O3 and Dotio's HUD places") {
    CHECK(kinetra_lab::saved_settings == kinetra_lab::SavedSet{SavedSetting::calm_mode, SavedSetting::sound,
                                                               SavedSetting::dotio_difficulty,
                                                               SavedSetting::dotio_hud});
    for (const auto setting : {SavedSetting::calm_mode, SavedSetting::sound, SavedSetting::dotio_difficulty,
                               SavedSetting::dotio_hud}) {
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
        // The next write keeps the format's version and leaves the guides out.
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
        // The next write starts afresh.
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
    // A file that holds every setting, as a build that saves them all wrote it.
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
