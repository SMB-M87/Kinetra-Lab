// Dotio's saved difficulty (dotio/presentation/settings_file.h): the difficulty last started
// round-trips through a store, is written only when it changes, a session started at a
// difficulty saves it, and a broken or newer file is set aside or kept.
#include "dotio/difficulty.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"

#include <doctest/doctest.h>

#include <memory>
#include <stdexcept>
#include <string>

TEST_CASE("Dotio's last difficulty survives a write and a read, and is written only when it changes") {
    kinetra_lab::MemoryStore store;
    CHECK_FALSE(dotio::saved_difficulty(store));
    CHECK(dotio::save_difficulty(store, 2));
    CHECK(dotio::saved_difficulty(store) == 2);
    CHECK_FALSE(dotio::save_difficulty(store, 2));
    CHECK(dotio::save_difficulty(store, 0));
    CHECK(dotio::saved_difficulty(store) == 0);
    // LEGENDARY, the fourth (#941), is saved and read back by its name.
    CHECK(dotio::save_difficulty(store, 3));
    CHECK(dotio::saved_difficulty(store) == 3);
    CHECK_THROWS_AS(dotio::save_difficulty(store, dotio::difficulty_count), std::invalid_argument);
}

TEST_CASE("a Dotio session started at a difficulty saves it in a run that keeps its settings") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto guide = kinetra_lab::guide_memory(store, "dotio");
    auto session = dotio::create_session(42, 0, guide);
    CHECK(dotio::saved_difficulty(*store) == 0);
    session = dotio::create_session(42, 2, guide);
    CHECK(dotio::saved_difficulty(*store) == 2);

    // A memory without run settings, as a test's own, saves nothing.
    const auto own = std::make_shared<kinetra_lab::GuideMemory>();
    session = dotio::create_session(42, 1, own);
    CHECK(own->store->entries().empty());

    // A run whose settings leave the difficulty out saves nothing either.
    const auto other = std::make_shared<kinetra_lab::MemoryStore>();
    const auto settings = std::make_shared<kinetra_lab::RunSettings>(
        other, kinetra_lab::saved_settings.without(kinetra_lab::SavedSetting::dotio_difficulty));
    session = dotio::create_session(42, 2, kinetra_lab::lab_memory(settings, "dotio"));
    CHECK_FALSE(other->read(dotio::settings_entry));
}

TEST_CASE("Dotio's difficulty left out of the saved settings is neither read nor written") {
    const auto without = kinetra_lab::saved_settings.without(kinetra_lab::SavedSetting::dotio_difficulty);
    kinetra_lab::MemoryStore store;
    CHECK_FALSE(dotio::save_difficulty(store, 2, without));
    CHECK_FALSE(store.read(dotio::settings_entry));
    REQUIRE(dotio::save_difficulty(store, 2));
    CHECK_FALSE(dotio::saved_difficulty(store, without));
    CHECK(dotio::saved_difficulty(store) == 2);
}

TEST_CASE("a broken settings file of Dotio is set aside, and a newer build's is kept") {
    for (const std::string data :
         {R"({"difficulty":"extreme"})", R"({"difficulty":2})", R"(["hard"])", R"("hard")"}) {
        CAPTURE(data);
        kinetra_lab::MemoryStore broken;
        REQUIRE(broken.write(dotio::settings_entry,
                             R"({"format":"dotio.settings","version":1,"data":)" + data + "}"));
        CHECK_FALSE(dotio::saved_difficulty(broken));
        CHECK(broken.read("dotio/settings.json.unreadable"));
        CHECK_FALSE(broken.read(dotio::settings_entry));
        CHECK(dotio::save_difficulty(broken, 1));
        CHECK(dotio::saved_difficulty(broken) == 1);
    }

    kinetra_lab::MemoryStore newer;
    const std::string text = R"({"format":"dotio.settings","version":2,"data":{"difficulty":"hard"}})";
    REQUIRE(newer.write(dotio::settings_entry, text));
    CHECK_FALSE(dotio::saved_difficulty(newer));
    CHECK_FALSE(dotio::save_difficulty(newer, 0));
    CHECK(newer.read(dotio::settings_entry) == text);
}
