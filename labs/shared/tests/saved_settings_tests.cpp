// The settings file of a run (kinetra_lab/saved_settings.h): the list of what is saved, a round
// trip through a store, a guide at its defaults left out, missing values kept from the fallback,
// broken files set aside and a newer build's file kept. When the guide writes it is tested with
// the guide, in guide_tests.cpp; a restart through files, in the launcher's menu_tests.cpp.
#include "kinetra_lab/saved_settings.h"

#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

namespace {

using kinetra_lab::Document;
using kinetra_lab::GuideSettings;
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

TEST_CASE("the list names the settings of decision O3") {
    CHECK(kinetra_lab::saved_settings ==
          kinetra_lab::SavedSet{SavedSetting::calm_mode, SavedSetting::sound, SavedSetting::tour_seen,
                                SavedSetting::hints_gone, SavedSetting::dotio_difficulty});
    for (const auto setting : {SavedSetting::calm_mode, SavedSetting::sound, SavedSetting::tour_seen,
                               SavedSetting::hints_gone, SavedSetting::dotio_difficulty}) {
        CHECK(kinetra_lab::saved(setting));
        CHECK_FALSE(kinetra_lab::saved_settings.without(setting).has(setting));
    }
    CHECK_FALSE(kinetra_lab::SavedSet{}.has(SavedSetting::calm_mode));
    CHECK(kinetra_lab::settings_format().format() == "kinetra-lab.settings");
    CHECK(kinetra_lab::settings_format().version() == 1);
}

TEST_CASE("the settings survive a write and a read, and a guide at its defaults is left out") {
    kinetra_lab::MemoryStore store;
    Settings settings{.calm = true, .sound_on = false, .volume = 0.5f};
    settings.guides["demo"] = GuideSettings{.tour_due = false, .hints_gone = {"move", "zoom"}};
    settings.guides["dotio"] = GuideSettings{.tour_due = true, .hints_gone = {"aim"}};
    settings.guides["i4sim"] = GuideSettings{};
    REQUIRE(kinetra_lab::save_settings(store, settings));

    const auto data = kinetra_lab::settings_data(settings);
    CHECK(data["calm_mode"] == true);
    CHECK(data["sound"]["on"] == false);
    CHECK(data["guides"]["demo"]["tour_seen"] == true);
    CHECK_FALSE(data["guides"]["dotio"].contains("tour_seen"));
    CHECK_FALSE(data["guides"].contains("i4sim"));

    const auto loaded = kinetra_lab::load_settings(store, defaults);
    CHECK(loaded.status == Document::Read::read);
    settings.guides.erase("i4sim");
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

TEST_CASE("a settings file that does not decode gives the fallback and is set aside") {
    for (const std::string data : {R"({"calm_mode":"yes"})", R"({"sound":{"volume":2}})",
                                   R"({"guides":{"demo":{"hints_gone":[1]}}})", R"([])"}) {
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
    settings.guides["demo"] = GuideSettings{.tour_due = false, .hints_gone = {"move"}};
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
    SUBCASE("the tour seen") {
        const auto which = kinetra_lab::saved_settings.without(SavedSetting::tour_seen);
        CHECK_FALSE(kinetra_lab::settings_data(settings, which)["guides"]["demo"].contains("tour_seen"));
        const auto loaded = kinetra_lab::load_settings(store, defaults, which).settings;
        CHECK(loaded.guides.at("demo").tour_due);
        CHECK(loaded.guides.at("demo").hints_gone == std::vector<std::string>{"move"});
    }
    SUBCASE("the hints gone") {
        const auto which = kinetra_lab::saved_settings.without(SavedSetting::hints_gone);
        CHECK_FALSE(kinetra_lab::settings_data(settings, which)["guides"]["demo"].contains("hints_gone"));
        const auto loaded = kinetra_lab::load_settings(store, defaults, which).settings;
        CHECK(loaded.guides.at("demo").hints_gone.empty());
        CHECK_FALSE(loaded.guides.at("demo").tour_due);
    }
    SUBCASE("every one") {
        const kinetra_lab::SavedSet none;
        CHECK(kinetra_lab::settings_data(settings, none).empty());
        CHECK(kinetra_lab::load_settings(store, defaults, none).settings == defaults);
    }
}

TEST_CASE("two guides' progress merges: a tour seen in either is seen, the hints gone are joined") {
    const GuideSettings mine{.tour_due = true, .hints_gone = {"move", "zoom"}};
    const GuideSettings theirs{.tour_due = false, .hints_gone = {"zoom", "aim"}};
    const auto both = kinetra_lab::merged(mine, theirs);
    CHECK_FALSE(both.tour_due);
    CHECK(both.hints_gone == std::vector<std::string>{"move", "zoom", "aim"});
    CHECK(kinetra_lab::merged(GuideSettings{}, GuideSettings{}) == GuideSettings{});
}
