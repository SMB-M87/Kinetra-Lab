#include "built_parks.h"
#include "parks_player.h"

#include "skatepark/look.h"
#include "skatepark/presentation/build_mode.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/watch_session.h"
#include "skatepark/watch_look.h"

#include <kinetra/simulation/geometry.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <set>
#include <string>

using namespace skatepark::testing;
using skatepark::ParksButton;
using Player = skatepark::testing::ParksPlayer;

namespace {

struct Drawn {
    std::size_t draws{}, triangles{};
};

Drawn drawn_by(const kinetra::LitScene &scene) {
    const auto triangles = [](const kinetra::LitPiece &piece) {
        return piece.mesh->mesh().indices.size() / 3;
    };
    Drawn drawn{.draws = 2};
    for (const auto &piece : scene.fixed)
        drawn.triangles += triangles(piece);
    std::set<const kinetra::LitMesh *> meshes;
    for (const auto &piece : scene.moving) {
        drawn.triangles += 2 * triangles(piece);
        meshes.insert(piece.mesh.get());
    }
    drawn.draws += 2 * meshes.size();
    return drawn;
}

std::string text_of(const skatepark::KeptPark &kept) {
    const auto written = skatepark::write_park(kept);
    REQUIRE(written.message == "");
    return written.text;
}

void ask_for_most_riders(Player &player) {
    player.tap(Key::b);
    player.tap(Key::v);
    REQUIRE(player.session->watch() != nullptr);
    for (const Key key : {Key::control, Key::down, Key::left, Key::control})
        player.tap(key);
    REQUIRE(player.session->watch()->riders().count() == skatepark::look::rider_choices.front());
    player.tap(Key::v);
    player.tap(Key::b);
    REQUIRE(player.session->build().open());
}

}

TEST_CASE("Ten built parks are real parks: they can be saved, opened, and drawn on a phone" *
          doctest::test_suite("long")) {
    const auto parks = built_parks();
    REQUIRE(parks.size() == 10);
    for (const auto &kept : parks) {
        CAPTURE(kept.name);
        const auto file = skatepark::read_park(text_of(kept));
        REQUIRE(file.ridable());
        CHECK(file.kept.park == kept.park);
        const auto triangles = skatepark::ParkModel(kept.park).triangles();
        MESSAGE(kept.name << ": " << kept.park.size() << " parts, " << triangles << " triangles");
        CHECK(triangles <= skatepark::most_park_triangles);
    }
}

TEST_CASE("Every built park is watched from the park the player is in, with fewer riders as it grows" *
          doctest::test_suite("long")) {
    std::set<std::size_t> counts;
    for (const auto &kept : built_parks()) {
        CAPTURE(kept.name);
        Player player(Way::keys, desktop, std::make_shared<MoodyStore>(), std::make_shared<GivenPage>());
        ask_for_most_riders(player);
        player.open_parks();
        player.press(ParksButton::open_file);
        player.browser->picks("given.json", text_of(kept));
        player.touch.frames(3);
        REQUIRE(player.session->park() == kept.park);
        player.tap(Key::b);
        REQUIRE_FALSE(player.session->build().open());
        player.tap(Key::v);
        const auto *watch = player.session->watch();
        REQUIRE(watch != nullptr);
        player.touch.frames(60);
        const auto riders = watch->riders().count();
        const auto drawn = drawn_by(watch->scene());
        MESSAGE(kept.name << ": " << riders << " riders, " << drawn.draws << " draws, " << drawn.triangles
                          << " triangles");
        CHECK(riders > 0);
        CHECK(watch->riders().ticks() > 0);
        CHECK(drawn.draws <= 40);
        CHECK(drawn.triangles <= skatepark::look::most_triangles);
        counts.insert(riders);
        player.tap(Key::v);
        CHECK(player.session->watch() == nullptr);
        CHECK(player.session->park() == kept.park);
    }
    for (const auto riders : skatepark::look::rider_choices)
        CHECK(counts.contains(riders));
}

TEST_CASE("A park file that comes while watching opens in the builder, and WATCH then shows that park" *
          doctest::test_suite("long")) {
    Player player(Way::keys, desktop, std::make_shared<MoodyStore>(), std::make_shared<GivenPage>());
    player.open_parks();
    player.press(ParksButton::open_file);
    player.press(ParksButton::back);
    player.tap(Key::b);
    player.tap(Key::v);
    REQUIRE(player.session->watch() != nullptr);
    player.touch.frames(3);
    REQUIRE(player.session->watch() != nullptr);
    player.browser->picks("given.json", text_of(kept_field("Given", 3)));
    player.touch.frames(3);
    CHECK(player.session->watch() == nullptr);
    CHECK(player.session->build().open());
    CHECK(player.session->park() == field(3));
    player.tap(Key::b);
    player.tap(Key::v);
    REQUIRE(player.session->watch() != nullptr);
    CHECK(player.session->watch()->riders().count() > 0);
}
