// Evo's saved generations and worlds in a run's store (evo/saves.h): their names sort by age,
// and what is saved reads back as it was.
#include "evo/archive.h"
#include "evo/saves.h"
#include "test_worlds.h"
#include <doctest/doctest.h>
#include <kinetra_lab/storage.h>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
/// A small meadow of grazers of two tribes and a hunter, each a random brain, run 2 seconds.
evo::World small_world(std::uint32_t seed) {
    std::mt19937 random(seed);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                             {evo::Brain::random(random, 0.6f), 1},
                                             {evo::Brain::random(random, 0.6f), 2, evo::Role::hunter}};
    evo::World world(evo::testing::bare(6, 2), seed, founders);
    evo::testing::run(world, 2 * static_cast<int>(evo::ticks_per_second(world.settings())));
    return world;
}
} // namespace

TEST_CASE("saved generations and worlds are named under evo/ so that a run's entries sort by age") {
    CHECK(evo::saves::generation_name("20261217-234507", 7, 60) ==
          "evo/generations/20261217-234507-seed7-0000000060s.evo");
    CHECK(evo::saves::generation_name("20261217-234507", 7, 600) >
          evo::saves::generation_name("20261217-234507", 7, 60));
    CHECK(evo::saves::world_name("20261217-234507", 1200) ==
          "evo/worlds/20261217-234507-tick000000001200.world");
    CHECK(kinetra_lab::valid_entry_name(evo::saves::world_name("20261217-234507", 1200)));
}

TEST_CASE("a world saved in a memory store reads back as the same world") {
    const auto settings = evo::testing::bare(6, 2);
    auto world = small_world(11);
    kinetra_lab::MemoryStore store;
    const auto name = evo::saves::save_world(store, world, "20261217-234507");
    REQUIRE(name == evo::saves::world_name("20261217-234507", world.ticks()));
    const auto text = store.read(name);
    REQUIRE(text);
    std::istringstream in(*text);
    auto back = evo::World::restored(in, settings);
    CHECK(evo::testing::stored(back) == evo::testing::stored(world));
    evo::testing::restore_and_compare(back, settings, 5, [](bool same) { REQUIRE(same); });
}

TEST_CASE("a generation saved in a memory store reads back as its creatures") {
    const auto world = small_world(12);
    kinetra_lab::MemoryStore store;
    const auto name = evo::saves::save_generation(store, world, "20261217-234507", 2);
    REQUIRE_FALSE(name.empty());
    std::istringstream in(*store.read(name));
    const auto read = evo::read(in);
    std::ostringstream again, original;
    evo::write(again, read);
    evo::write(original, evo::snapshot(world, world.seed()));
    CHECK(again.str() == original.str());
    CHECK(read.creatures.size() == world.creatures().size());
}

TEST_CASE("Evo's budget removes the oldest save first, whether it is a generation or a world") {
    // A world of an old run, then generations of two later runs, in a budget of two entries' room:
    // the old run's world is the oldest, and it is what goes.
    kinetra_lab::MemoryStore store;
    const kinetra_lab::Budget budget{kinetra_lab::budgets::evo().prefix, 20, 0, {}};
    const auto old_world = evo::saves::world_name("20260101-000000", 1800);
    const auto first = evo::saves::generation_name("20261217-000000", 7, 60);
    const auto second = evo::saves::generation_name("20261218-000000", 7, 60);
    REQUIRE(kinetra_lab::write_within(store, budget, old_world, std::string(10, 'w')));
    REQUIRE(kinetra_lab::write_within(store, budget, first, std::string(10, 'g')));
    REQUIRE(kinetra_lab::write_within(store, budget, second, std::string(10, 'g')));
    CHECK_FALSE(store.read(old_world));
    CHECK(store.read(first));
    CHECK(store.read(second));
}

TEST_CASE("a run's generations sort by age past a day of seconds and up to the largest padded one") {
    const std::string stamp = "20261217-234507";
    CHECK(evo::saves::generation_name(stamp, 7, 9) < evo::saves::generation_name(stamp, 7, 10));
    CHECK(evo::saves::generation_name(stamp, 7, 86'399) < evo::saves::generation_name(stamp, 7, 86'400));
    CHECK(evo::saves::generation_name(stamp, 7, 999'999'999) <
          evo::saves::generation_name(stamp, 7, 9'999'999'999));
    CHECK(kinetra_lab::valid_entry_name(evo::saves::generation_name(stamp, 4'294'967'295U, 9'999'999'999)));
}

namespace {
/// A store whose backend has no room for any write, as a full browser storage.
class FullStore final : public kinetra_lab::Store {
  private:
    [[nodiscard]] std::optional<std::string> load(const std::string &) const override { return std::nullopt; }
    bool save(const std::string &, std::string_view) override { return false; }
    void erase(const std::string &) override {}
    [[nodiscard]] std::vector<kinetra_lab::StoreEntry> list() const override { return {}; }
};
} // namespace

TEST_CASE("a save into a store with no room for it says so with an empty name") {
    const auto world = small_world(13);
    FullStore store;
    CHECK(evo::saves::save_world(store, world, "20261217-234507").empty());
    CHECK(evo::saves::save_generation(store, world, "20261217-234507", 2).empty());
}
