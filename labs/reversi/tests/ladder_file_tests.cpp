#include "reversi/presentation/ladder_file.h"
#include "reversi/testing/throwing_store.h"

#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/page_storage.h"

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace reversi;
using kinetra_lab::Document;
using kinetra_lab::MemoryStore;

namespace {
class FullStore final : public kinetra_lab::Store {
  public:
    explicit FullStore(std::string text) : text_(std::move(text)) {}

  private:
    std::optional<std::string> load(const std::string &) const override { return text_; }
    bool save(const std::string &, std::string_view) override { return false; }
    void erase(const std::string &) override { text_.reset(); }
    std::vector<kinetra_lab::StoreEntry> list() const override { return {}; }

    std::optional<std::string> text_;
};

struct DataFolder {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("reversi_ladder_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    DataFolder() = default;
    DataFolder(const DataFolder &) = delete;
    DataFolder &operator=(const DataFolder &) = delete;
    ~DataFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

std::string ladder_text(const std::string &data, int version = 1) {
    return R"({"format": "reversi.ladder", "version": )" + std::to_string(version) + R"(, "data": )" + data +
           "}";
}
}

TEST_CASE("results round-trip through a store, one opponent per key") {
    MemoryStore store;
    CHECK(load_ladder(store).status == Document::Read::fresh);
    CHECK(load_ladder(store).ladder == Ladder{});
    REQUIRE(keep_result(store, Opponent::random, Result::won));
    REQUIRE(keep_result(store, Opponent::random, Result::drawn));
    const auto kept = keep_result(store, Opponent::alpha_beta, Result::lost);
    REQUIRE(kept);
    const auto loaded = load_ladder(store);
    CHECK(loaded.status == Document::Read::read);
    CHECK(loaded.ladder == *kept);
    CHECK(loaded.ladder.tally(Opponent::random) == Tally{.won = 1, .drawn = 1});
    CHECK(loaded.ladder.tally(Opponent::alpha_beta) == Tally{.lost = 1});
    const auto document = nlohmann::json::parse(*store.read(ladder_entry));
    CHECK(document.at("format") == "reversi.ladder");
    CHECK(document.at("version") == 1);
    const auto &opponents = document.at("data").at("opponents");
    CHECK(opponents.size() == 2);
    CHECK(opponents.at("random").at("won") == 1);
    CHECK(opponents.at("alpha-beta-4").at("lost") == 1);
}

TEST_CASE("a broken ladder is set aside and counting starts again") {
    for (const std::string &broken :
         {std::string("no json"), std::string(R"({"format": "dotio.record", "version": 1, "data": {}})"),
          ladder_text("[]"), ladder_text(R"({"opponents": 3})"),
          ladder_text(R"({"opponents": {"random": {"won": -1, "drawn": 0, "lost": 0}}})"),
          ladder_text(R"({"opponents": {"random": {"won": 1.5, "drawn": 0, "lost": 0}}})"),
          ladder_text(R"({"opponents": {"random": {"won": 18446744073709551615, "drawn": 0, "lost": 0}}})"),
          ladder_text(R"({"opponents": {"random": {"won": 1}}})")}) {
        CAPTURE(broken);
        MemoryStore store;
        store.write(ladder_entry, broken);
        CHECK(load_ladder(store).status == Document::Read::unreadable);
        CHECK(store.read(std::string(ladder_entry) + ".unreadable") == broken);
        const auto kept = keep_result(store, Opponent::random, Result::won);
        REQUIRE(kept);
        CHECK(kept->tally(Opponent::random) == Tally{.won = 1});
        CHECK(load_ladder(store).ladder == *kept);
    }
}

TEST_CASE("a newer ladder and one that cannot be set aside are never written over") {
    MemoryStore newer;
    const auto text = ladder_text(R"({"opponents": []})", 2);
    newer.write(ladder_entry, text);
    CHECK(load_ladder(newer).status == Document::Read::newer);
    CHECK_FALSE(keep_result(newer, Opponent::random, Result::won));
    CHECK(newer.read(ladder_entry) == text);
    FullStore full("no json");
    CHECK_FALSE(keep_result(full, Opponent::random, Result::won));
    CHECK(full.read(ladder_entry) == "no json");
}

TEST_CASE("an opponent or a field this version does not know breaks nothing") {
    const auto ladder = ladder_from(nlohmann::json::parse(
        R"({"games": 7, "opponents": {"oracle": 1, "solver": {"won": 2, "drawn": 0, "lost": 5, "best": 9}}})"));
    CHECK(ladder.tally(Opponent::solver) == Tally{.won = 2, .lost = 5});
}

TEST_CASE("the ladder and the color survive a reload of the page") {
    const auto page = std::make_shared<kinetra_lab::testing::FakePageStorage::Keys>();
    {
        kinetra_lab::WebStore store(std::make_unique<kinetra_lab::testing::FakePageStorage>(page));
        REQUIRE(keep_result(store, Opponent::strategist, Result::won));
        CHECK(save_color(store, Side::white));
    }
    kinetra_lab::WebStore store(std::make_unique<kinetra_lab::testing::FakePageStorage>(page));
    CHECK(load_ladder(store).ladder.beaten(Opponent::strategist));
    CHECK(saved_color(store) == Side::white);
}

TEST_CASE("the ladder and the color come back from the data folder in a new run") {
    const DataFolder folder;
    {
        kinetra_lab::FolderStore store(folder.path);
        REQUIRE(keep_result(store, Opponent::solver, Result::won));
        REQUIRE(keep_result(store, Opponent::solver, Result::lost));
        REQUIRE(save_color(store, Side::white));
    }
    kinetra_lab::FolderStore store(folder.path);
    CHECK(load_ladder(store).status == Document::Read::read);
    CHECK(load_ladder(store).ladder.tally(Opponent::solver) == Tally{.won = 1, .lost = 1});
    CHECK(saved_color(store) == Side::white);
    store.write(ladder_entry, "cut o");
    const auto kept = keep_result(store, Opponent::random, Result::drawn);
    REQUIRE(kept);
    CHECK(store.read(std::string(ladder_entry) + ".unreadable") == "cut o");
    kinetra_lab::FolderStore later(folder.path);
    CHECK(load_ladder(later).ladder.tally(Opponent::random) == Tally{.drawn = 1});
    CHECK(load_ladder(later).ladder.tally(Opponent::solver) == Tally{});
}

TEST_CASE("a tally at its most games is read, stays there with one more, and one above it is refused") {
    const auto with_won = [](int won) {
        return ladder_text(R"({"opponents": {"greedy": {"won": )" + std::to_string(won) +
                           R"(, "drawn": 0, "lost": 0}}})");
    };
    MemoryStore store;
    store.write(ladder_entry, with_won(Ladder::most_games));
    CHECK(load_ladder(store).ladder.tally(Opponent::greedy) == Tally{.won = Ladder::most_games});
    REQUIRE(keep_result(store, Opponent::greedy, Result::won));
    CHECK(load_ladder(store).status == Document::Read::read);
    CHECK(load_ladder(store).ladder.tally(Opponent::greedy) == Tally{.won = Ladder::most_games});
    store.write(ladder_entry, with_won(Ladder::most_games + 1));
    CHECK(load_ladder(store).status == Document::Read::unreadable);
}

TEST_CASE("a folder that cannot be written or read keeps its files, and costs only the saving") {
    testing::ThrowingStore store;
    REQUIRE(keep_result(store, Opponent::greedy, Result::won));
    REQUIRE(save_color(store, Side::white));
    const auto ladder = store.kept.read(ladder_entry), settings = store.kept.read(settings_entry);
    for (const bool reading : {false, true}) {
        CAPTURE(reading);
        store.fail_read = reading;
        store.fail_write = !reading;
        CHECK_FALSE(keep_result(store, Opponent::greedy, Result::lost));
        CHECK_FALSE(save_color(store, Side::black));
        CHECK(load_ladder(store).ladder.tally(Opponent::greedy).won == (reading ? 0 : 1));
        CHECK(saved_color(store) == (reading ? Side::black : Side::white));
    }
    store.fail_read = store.fail_write = false;
    CHECK(store.kept.read(ladder_entry) == ladder);
    CHECK(store.kept.read(settings_entry) == settings);
    CHECK(store.kept.entries().size() == 2);
}

TEST_CASE("a broken file that cannot be set aside is left as it is") {
    testing::ThrowingStore store;
    for (const std::string text : {"cut o", R"({"format": "reversi.ladder", "version": 1, "data": 3})"}) {
        CAPTURE(text);
        store.kept.write(ladder_entry, text);
        store.fail_write = true;
        CHECK(load_ladder(store).status == Document::Read::unreadable);
        CHECK_FALSE(keep_result(store, Opponent::greedy, Result::won));
        CHECK(store.kept.read(ladder_entry) == text);
    }
}

TEST_CASE("the color is Black until White is saved, and a broken or newer file gives Black") {
    MemoryStore store;
    CHECK(saved_color(store) == Side::black);
    CHECK_FALSE(save_color(store, Side::black));
    CHECK(store.entries().empty());
    CHECK(save_color(store, Side::white));
    CHECK(saved_color(store) == Side::white);
    CHECK_FALSE(save_color(store, Side::white));
    CHECK(save_color(store, Side::black));
    CHECK(saved_color(store) == Side::black);
    for (const char *data : {"[]", R"({"color": "red"})", R"({"color": 1})"}) {
        store.write(settings_entry,
                    std::string(R"({"format": "reversi.settings", "version": 1, "data": )") + data + "}");
        CHECK(saved_color(store) == Side::black);
        CHECK(save_color(store, Side::white));
        CHECK(saved_color(store) == Side::white);
    }
    const std::string newer = R"({"format": "reversi.settings", "version": 2, "data": {}})";
    store.write(settings_entry, newer);
    CHECK(saved_color(store) == Side::black);
    CHECK_FALSE(save_color(store, Side::white));
    CHECK(store.read(settings_entry) == newer);
}
