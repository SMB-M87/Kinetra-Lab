#include "build_helpers.h"
#include "parks_player.h"

#include "skatepark/presentation/park_model.h"
#include "skatepark/unsaved_park.h"

#include <kinetra/runtime/settings_view.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using skatepark::ParksButton;
using skatepark::ParksPage;
using skatepark::testing::desktop;
using skatepark::testing::field;
using skatepark::testing::field_start;
using skatepark::testing::kept_field;
using skatepark::testing::MoodyStore;
using skatepark::testing::phone;
using skatepark::testing::screens;
using skatepark::testing::small_phone;
using skatepark::testing::Way;
using skatepark::testing::ways;
using Player = skatepark::testing::ParksPlayer;

namespace {

constexpr std::string_view mine = "skatepark/scenes/mine.json";

struct Closed {
    skatepark::Park built;
    std::string file;
    std::shared_ptr<MoodyStore> store{std::make_shared<MoodyStore>()};
};

Closed closed_while_building(Way way = Way::keys, std::string name = "Mine") {
    Closed closed;
    closed.file = skatepark::write_park(kept_field(std::move(name), 1)).text;
    closed.store->write(mine, closed.file);
    Player player(way, desktop, closed.store);
    player.open_parks();
    player.choose(mine);
    player.press(ParksButton::open);
    player.build_something();
    closed.built = player.session->park();
    return closed;
}

Closed closed_with_a_copy(const std::string &name = "Mine", skatepark::Park built = field(2)) {
    Closed closed{.built = std::move(built), .file = skatepark::write_park(kept_field(name, 1)).text};
    closed.store->write(mine, closed.file);
    const std::string entry(mine);
    skatepark::UnsavedPark(closed.store, false).follow({closed.built, field_start, name, entry, true}, 0);
    return closed;
}

std::shared_ptr<MoodyStore> store_with_a_copy_too_large_to_draw(const std::string &name) {
    skatepark::KeptPark hills{name, {{.kind = skatepark::PartKind::terrain}}, {}};
    auto &grid = hills.park[0].grid;
    for (int line = 0; line < 256; ++line)
        grid.across.push_back(static_cast<float>(line) - 127.5F);
    grid.along = grid.across;
    grid.heights.assign(grid.across.size() * grid.along.size(), 0);
    const auto park = skatepark::write_park(hills);
    REQUIRE(park.message.empty());
    auto store = std::make_shared<MoodyStore>();
    store->write(skatepark::unsaved_entry,
                 kinetra_lab::encode_scene(skatepark::unsaved_format, skatepark::unsaved_version, name, "",
                                           {{"entry", ""}, {"park", park.text}}));
    return store;
}

std::string shown_by(const Player &player) {
    std::string shown;
    for (const auto &words : player.picture().words)
        if (words.at.y <= player.picture().told.bottom())
            shown += words.text + ' ';
    return shown;
}

std::vector<std::string> longest_names() {
    std::vector<std::string> names{std::string(60, 'W'), std::string(60, '@')};
    for (const std::size_t word : {4U, 9U, 13U, 20U, 24U}) {
        names.emplace_back(60, 'W');
        for (std::size_t at = word; at < 59; at += word + 1)
            names.back()[at] = ' ';
    }
    return names;
}

constexpr skatepark::Spot free_corner{.place = {-55, -15}, .turn = 0};

skatepark::Park beside_a_hill_with_room_for_one(skatepark::PartKind kind) {
    using skatepark::PartKind;
    using skatepark::testing::offered;
    skatepark::Builder builder({{.kind = PartKind::terrain,
                                 .surface = skatepark::Surface::grass,
                                 .grid = {.across = {-15, 15}, .along = {-15, 15}, .heights = {0, 1, 0, 1}}},
                                {.kind = PartKind::ground,
                                 .surface = skatepark::Surface::asphalt,
                                 .place = {-40, 0},
                                 .sizes = {{skatepark::Size::length, 40}, {skatepark::Size::width, 40}}}});
    std::vector<Vec2> spots;
    for (float x = -57; x > -140; x -= 14)
        for (float y = 70; y > 20; y -= 10)
            spots.push_back({x, y});
    const auto need = skatepark::triangles_of(offered(kind));
    auto left = skatepark::most_park_triangles - skatepark::ParkModel(builder.park()).triangles();
    for (const auto filling : {PartKind::bowl, PartKind::quarter, PartKind::pad}) {
        auto part = offered(filling);
        for (const auto each = skatepark::triangles_of(part); each + need <= left; left -= each) {
            REQUIRE_FALSE(spots.empty());
            part.place = spots.back();
            spots.pop_back();
            REQUIRE(builder.place(part).allowed());
        }
    }
    REQUIRE(left < 2 * need);
    return builder.park();
}

bool copied(const MoodyStore &store) {
    return store.read(skatepark::unsaved_entry).has_value();
}

}

TEST_CASE("Closing with an unsaved park offers it at the next start, for every way of operating" *
          doctest::test_suite("long")) {
    for (const auto way : ways)
        for (const Vec2 viewport : screens) {
            CAPTURE(static_cast<int>(way));
            CAPTURE(viewport.x);
            const auto closed = closed_while_building();
            CHECK(closed.store->read(mine) == closed.file);
            Player next(way, viewport, closed.store);
            REQUIRE(next.parks().visible());
            CHECK(next.parks().page() == ParksPage::question);
            CHECK(next.parks().told().find("\"Mine\"") != std::string::npos);
            CHECK(next.session->park() == field());
            next.press(ParksButton::yes);
            CHECK_FALSE(next.parks().visible());
            CHECK(next.session->build().open());
            CHECK(next.session->park() == closed.built);
            CHECK(next.parks().unsaved(next.session->park()));
            CHECK(copied(*closed.store));
            CHECK(closed.store->read(mine) == closed.file);
            next.open_parks();
            CHECK(next.parks().entry() == mine);
            next.press(ParksButton::save);
            next.touch.frames(1);
            CHECK(skatepark::load_park(*closed.store, mine).kept.park == closed.built);
            CHECK_FALSE(copied(*closed.store));
        }
}

TEST_CASE("The last change before WATCH opens is kept while you watch the riders") {
    Player player;
    const auto kept = [&] {
        const skatepark::UnsavedPark copy(player.store, false);
        return copy.waiting() && copy.waiting()->file.kept.park == player.session->park();
    };
    player.build_something();
    player.touch.frames(60 * 5);
    REQUIRE(kept());
    player.build_something();
    player.build_something();
    player.tap(Key::b);
    player.tap(Key::v);
    REQUIRE(player.session->watch());
    REQUIRE_FALSE(kept());
    player.touch.frames(60 * 5);
    REQUIRE(player.session->watch());
    CHECK(kept());
}

TEST_CASE("Starting in WATCH offers the unsaved park once you go back to the ride") {
    const auto closed = closed_while_building();
    REQUIRE(copied(*closed.store));
    const auto guide = Player::memory(closed.store);
    const auto session = skatepark::create_session(field(), field_start, guide);
    kinetra_lab::testing::TouchSession touch{*session, {}};
    touch.camera.viewport = desktop;
    session->open_watch();
    touch.frames(5);
    REQUIRE(session->watch());
    CHECK_FALSE(session->parks().visible());
    CHECK(copied(*closed.store));
    touch.input.tap(Key::v);
    touch.frames(3);
    REQUIRE_FALSE(session->watch());
    CHECK(session->parks().visible());
    CHECK(session->parks().page() == ParksPage::question);
    CHECK(copied(*closed.store));
}

TEST_CASE("Without an answer the park waits, and building cannot begin over it") {
    const auto closed = closed_while_building();
    const auto text = closed.store->read(skatepark::unsaved_entry);
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        Player next(way, desktop, closed.store);
        next.press(ParksButton::no);
        CHECK_FALSE(next.parks().visible());
        CHECK_FALSE(next.session->build().open());
        next.touch.frames(300);
        CHECK_FALSE(next.parks().visible());
        next.tap(Key::b);
        CHECK(next.parks().visible());
        CHECK_FALSE(next.session->build().open());
        next.tap(Key::escape);
        CHECK_FALSE(next.parks().visible());
        next.session.reset();
        CHECK(closed.store->read(skatepark::unsaved_entry) == text);
    }
}

TEST_CASE("Throwing the unsaved park away leaves the saved one and asks nothing again") {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        const auto closed = closed_while_building();
        {
            Player next(way, desktop, closed.store);
            next.press(ParksButton::other);
            CHECK_FALSE(copied(*closed.store));
            CHECK_FALSE(next.parks().visible());
            next.tap(Key::b);
            CHECK(next.session->build().open());
        }
        CHECK(closed.store->read(mine) == closed.file);
        CHECK_FALSE(Player(way, desktop, closed.store).parks().visible());
    }
}

TEST_CASE("Leaving without saving, or opening another park without saving, leaves nothing to offer") {
    for (const bool leaves : {true, false}) {
        CAPTURE(leaves);
        auto store = std::make_shared<MoodyStore>();
        {
            Player player(Way::keys, desktop, store);
            player.build_something();
            player.touch.frames(1);
            CHECK(copied(*store));
            if (leaves) {
                player.leave();
            } else {
                player.open_parks();
                player.choose("");
                player.press(ParksButton::open);
            }
            player.press(ParksButton::other);
            player.touch.frames(1);
        }
        CHECK_FALSE(copied(*store));
    }
}

TEST_CASE("Staying after the question before leaving keeps the copy") {
    auto store = std::make_shared<MoodyStore>();
    {
        Player player(Way::keys, desktop, store);
        player.build_something();
        player.leave();
        player.press(ParksButton::no);
    }
    CHECK(copied(*store));
}

TEST_CASE("The key that starts Skatepark does not answer the question") {
    const auto closed = closed_while_building();
    for (const Key key : {Key::enter, Key::space, Key::pad_a, Key::escape, Key::pad_b}) {
        const auto guide = Player::memory(closed.store);
        const auto session = skatepark::create_session(field(), field_start, guide);
        kinetra_lab::testing::TouchSession touch{*session, {}};
        touch.camera.viewport = desktop;
        touch.input.press(key);
        touch.frames(5);
        CHECK(session->parks().visible());
        CHECK(session->park() == field());
        touch.input.release(key);
        touch.frames(2);
        CHECK(session->parks().visible());
    }
}

TEST_CASE("The first key ever pressed in a session answers the question with the marked answer") {
    for (const Key key : {Key::enter, Key::space, Key::pad_a}) {
        CAPTURE(static_cast<int>(key));
        const auto closed = closed_while_building();
        const auto guide = Player::memory(closed.store);
        const auto session = skatepark::create_session(field(), field_start, guide);
        kinetra_lab::testing::TouchSession touch{*session, {}};
        touch.camera.viewport = desktop;
        touch.frames(100);
        REQUIRE(session->parks().visible());
        touch.input.press(key);
        touch.frames(15);
        touch.input.release(key);
        touch.frames(5);
        CHECK_FALSE(session->parks().visible());
        CHECK(session->build().open());
        CHECK(session->park() == closed.built);
    }
}

TEST_CASE("A copy that cannot be opened is told, and it goes only when the player says so") {
    for (const bool newer : {true, false}) {
        CAPTURE(newer);
        auto store = std::make_shared<MoodyStore>();
        const auto text = newer ? kinetra_lab::encode_scene(skatepark::unsaved_format,
                                                            skatepark::unsaved_version + 1, "A", "", {})
                                : std::string("{");
        store->write(skatepark::unsaved_entry, text);
        {
            Player player(Way::mouse, small_phone, store);
            REQUIRE(player.parks().visible());
            CHECK_FALSE(player.offers(ParksButton::yes));
            CHECK((player.parks().told().find("newer") != std::string::npos) == newer);
            player.press(ParksButton::no);
        }
        CHECK(store->read(skatepark::unsaved_entry) == text);
        Player player(Way::keys, desktop, store);
        player.press(ParksButton::other);
        CHECK_FALSE(copied(*store));
        player.tap(Key::b);
        CHECK(player.session->build().open());
    }
}

TEST_CASE(
    "A copy with a floor hidden by the grass is told with its reason, and it goes only when thrown away") {
    auto store = std::make_shared<MoodyStore>();
    const auto text = skatepark::testing::copy_with_a_hidden_floor();
    store->write(skatepark::unsaved_entry, text);
    Player player(Way::keys, desktop, store);
    REQUIRE(player.parks().visible());
    CHECK_FALSE(player.offers(ParksButton::yes));
    CHECK(player.parks().told().find(skatepark::testing::hidden_floor_told) != std::string::npos);
    CHECK(player.session->park() == field());
    player.press(ParksButton::no);
    CHECK_FALSE(player.parks().visible());
    CHECK(store->read(skatepark::unsaved_entry) == text);
    player.tap(Key::b);
    REQUIRE(player.parks().visible());
    CHECK_FALSE(player.session->build().open());
    player.press(ParksButton::other);
    CHECK_FALSE(copied(*store));
    CHECK_FALSE(player.parks().visible());
}

TEST_CASE("A copy that cannot be thrown away does not keep the player from building") {
    const auto closed = closed_while_building();
    closed.store->feels(MoodyStore::Mood::refuses_removing);
    Player next(Way::keys, desktop, closed.store);
    next.press(ParksButton::other);
    REQUIRE(next.parks().visible());
    CHECK(next.parks().told().find("could not be removed") != std::string::npos);
    CHECK_FALSE(next.offers(ParksButton::other));
    next.press(ParksButton::no);
    CHECK_FALSE(next.parks().visible());
    next.tap(Key::b);
    CHECK(next.session->build().open());
}

TEST_CASE("The list of parks says that what is not saved cannot be kept on a full disk") {
    Player player;
    player.store->feels(MoodyStore::Mood::full);
    player.build_something();
    player.open_parks();
    CHECK(player.parks().told().find("no room") != std::string::npos);
    player.press(ParksButton::back);
    CHECK(player.session->build().open());
}

TEST_CASE("A copy equal to the saved park is not offered") {
    auto store = std::make_shared<MoodyStore>();
    store->write(mine, skatepark::write_park(kept_field("Mine", 1)).text);
    const std::string name = "Mine", entry(mine);
    const auto park = field(1);
    skatepark::UnsavedPark(store, false).follow({park, field_start, name, entry, true}, 0);
    REQUIRE(copied(*store));
    Player player(Way::keys, desktop, store);
    CHECK_FALSE(player.parks().visible());
    CHECK_FALSE(copied(*store));
}

TEST_CASE("The unsaved park of a saved one that is gone or renamed never overwrites another") {
    for (const bool gone : {true, false}) {
        CAPTURE(gone);
        const auto closed = closed_while_building();
        const auto other = skatepark::write_park(kept_field("Other", 2)).text;
        if (gone)
            closed.store->remove(mine);
        else
            closed.store->write(mine, other);
        Player next(Way::finger, phone, closed.store);
        next.press(ParksButton::yes);
        CHECK(next.session->park() == closed.built);
        next.open_parks();
        CHECK(next.parks().entry().empty());
        next.press(ParksButton::save);
        CHECK(next.parks().name() == "Mine");
        CHECK_FALSE(next.parks().unsaved(closed.built));
        if (!gone)
            CHECK(closed.store->read(mine) == other);
    }
}

TEST_CASE("GO ON waits while the saved park cannot be read, and then still saves to that park" *
          doctest::test_suite("long")) {
    for (const auto mood : {MoodyStore::Mood::refuses_listing, MoodyStore::Mood::refuses_reading})
        for (const auto way : ways) {
            CAPTURE(static_cast<int>(mood));
            CAPTURE(static_cast<int>(way));
            const auto closed = closed_with_a_copy();
            const auto text = closed.store->read(skatepark::unsaved_entry);
            Player next(way, small_phone, closed.store);
            closed.store->feels(mood);
            for (int tries = 0; tries < 2; ++tries) {
                next.press(ParksButton::yes);
                REQUIRE(next.parks().visible());
                CHECK(next.parks().page() == ParksPage::question);
                CHECK(next.parks().told().find("\"Mine\" could not be read") != std::string::npos);
                const auto &words = next.picture().words;
                CHECK(std::ranges::any_of(
                    words, [](const auto &line) { return line.text.find("again.") != std::string::npos; }));
                CHECK(next.offers(ParksButton::other));
                CHECK(next.session->park() == field());
            }
            closed.store->feels(MoodyStore::Mood::fine);
            CHECK(closed.store->read(skatepark::unsaved_entry) == text);
            next.press(ParksButton::yes);
            CHECK_FALSE(next.parks().visible());
            CHECK(next.session->park() == closed.built);
            next.open_parks();
            CHECK(next.parks().entry() == mine);
            next.press(ParksButton::save);
            next.touch.frames(1);
            CHECK(skatepark::load_park(*closed.store, mine).kept.park == closed.built);
            CHECK(closed.store->entries().size() == 1);
        }
}

TEST_CASE("A list that could not be read when the question came does not make the saved park gone") {
    const auto closed = closed_with_a_copy();
    closed.store->feels(MoodyStore::Mood::refuses_listing);
    Player next(Way::keys, desktop, closed.store);
    REQUIRE(next.parks().page() == ParksPage::question);
    closed.store->feels(MoodyStore::Mood::fine);
    next.press(ParksButton::yes);
    CHECK(next.session->park() == closed.built);
    next.open_parks();
    CHECK(next.parks().entry() == mine);
}

TEST_CASE("After a saved park that could not be read, NOT NOW keeps the copy and THROW IT AWAY removes it" *
          doctest::test_suite("long")) {
    for (const auto button : {ParksButton::no, ParksButton::other}) {
        CAPTURE(static_cast<int>(button));
        const auto closed = closed_with_a_copy();
        Player next(Way::keys, desktop, closed.store);
        closed.store->feels(MoodyStore::Mood::refuses_listing);
        next.press(ParksButton::yes);
        REQUIRE(next.parks().visible());
        next.press(button);
        CHECK_FALSE(next.parks().visible());
        CHECK(copied(*closed.store) == (button == ParksButton::no));
        closed.store->feels(MoodyStore::Mood::fine);
        CHECK(closed.store->read(mine) == closed.file);
        next.tap(Key::b);
        CHECK(next.parks().visible() == (button == ParksButton::no));
    }
}

TEST_CASE("A copy of no saved park goes on as a new park while the store cannot be read" *
          doctest::test_suite("long")) {
    const auto park = skatepark::write_park(kept_field("Mine", 1)).text;
    for (const std::string entry : {"", "reversi/mine.json", "../mine.json"}) {
        CAPTURE(entry);
        auto store = std::make_shared<MoodyStore>();
        store->write(skatepark::unsaved_entry,
                     kinetra_lab::encode_scene(skatepark::unsaved_format, skatepark::unsaved_version, "Mine",
                                               "", {{"entry", entry}, {"park", park}}));
        Player next(Way::keys, desktop, store);
        REQUIRE(next.parks().page() == ParksPage::question);
        store->feels(MoodyStore::Mood::refuses_listing);
        next.press(ParksButton::yes);
        CHECK_FALSE(next.parks().visible());
        CHECK(next.session->park() == field(1));
        CHECK(next.parks().entry().empty());
    }
}

TEST_CASE("A copy of a saved park that is damaged goes on as a new park, and the damaged file stays") {
    const auto closed = closed_with_a_copy();
    closed.store->write(mine, "{");
    Player next(Way::keys, desktop, closed.store);
    next.press(ParksButton::yes);
    CHECK(next.session->park() == closed.built);
    next.open_parks();
    CHECK(next.parks().entry().empty());
    CHECK(closed.store->read(mine) == "{");
}

TEST_CASE(
    "The reason why GO ON waits stays on the screen and apart from the answers, with the longest name too" *
    doctest::test_suite("long")) {
    const std::string longest(60, 'W');
    for (const Vec2 viewport : screens)
        for (const auto way : {Way::finger, Way::mouse}) {
            CAPTURE(viewport.x);
            const auto closed = closed_with_a_copy(longest);
            Player player(way, viewport, closed.store);
            REQUIRE(player.parks().page() == ParksPage::question);
            closed.store->feels(MoodyStore::Mood::refuses_reading);
            player.press(ParksButton::yes);
            REQUIRE(player.parks().told().find("try again") != std::string::npos);
            const auto &picture = player.picture();
            CHECK(picture.panel.left() >= 0);
            CHECK(picture.panel.right() <= viewport.x);
            CHECK(picture.panel.top() >= kinetra::SettingsOverlay::toolbar_height);
            CHECK(picture.panel.bottom() <= viewport.y);
            CHECK(picture.cells.size() == 3);
            for (const auto &cell : picture.cells) {
                CHECK_FALSE(kinetra_lab::testing::covers(cell.rect, picture.told));
                CHECK(cell.rect.bottom() <= picture.panel.bottom());
                CHECK(cell.rect.size.y >= 44);
            }
            std::string shown;
            for (const auto &words : picture.words) {
                CHECK(words.at.y <= picture.told.bottom());
                shown += words.text + ' ';
            }
            CAPTURE(shown);
            CHECK(shown.find("try again.") != std::string::npos);
        }
}

TEST_CASE("Every answer to a refused GO ON is on the screen to its last word, with every longest name" *
          doctest::test_suite("long")) {
    for (const auto &name : longest_names())
        for (const Vec2 viewport : {small_phone, phone}) {
            CAPTURE(name);
            CAPTURE(viewport.x);
            const auto closed = closed_with_a_copy(name);
            Player player(Way::finger, viewport, closed.store);
            REQUIRE(player.parks().page() == ParksPage::question);
            closed.store->feels(MoodyStore::Mood::refuses_reading);
            player.press(ParksButton::yes);
            CHECK(shown_by(player).find("could not be read: try again.") != std::string::npos);
            player.touch.input.drop("given.json");
            player.touch.frames(3);
            player.press(ParksButton::no);
            CHECK(shown_by(player).find("then open the file again.") != std::string::npos);
        }
}

TEST_CASE("The refusal of a copy too large to draw is on the screen to its last word on the smallest phone" *
          doctest::test_suite("long")) {
    for (const auto &name : longest_names()) {
        CAPTURE(name);
        Player player(Way::finger, {320, 568}, store_with_a_copy_too_large_to_draw(name));
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::yes);
        CHECK(shown_by(player).find("so it cannot be opened.") != std::string::npos);
    }
}

TEST_CASE("A copy equal to a saved park that could not be read goes on with nothing left to save") {
    const auto closed = closed_with_a_copy("Mine", field(1));
    closed.store->feels(MoodyStore::Mood::refuses_listing);
    Player next(Way::keys, desktop, closed.store);
    REQUIRE(next.parks().page() == ParksPage::question);
    CHECK(copied(*closed.store));
    closed.store->feels(MoodyStore::Mood::fine);
    next.press(ParksButton::yes);
    next.touch.frames(2);
    CHECK(next.session->park() == closed.built);
    CHECK(next.parks().entry() == mine);
    CHECK_FALSE(next.parks().unsaved(next.session->park()));
    CHECK_FALSE(copied(*closed.store));
    CHECK(closed.store->read(mine) == closed.file);
}

TEST_CASE("A saved park found gone, renamed, newer or damaged after GO ON waited is never written over" *
          doctest::test_suite("long")) {
    const auto other = skatepark::write_park(kept_field("Other", 3)).text;
    for (const auto &now_there :
         {std::string(), other, skatepark::testing::newer_park("Mine"), std::string("{")}) {
        CAPTURE(now_there);
        const auto closed = closed_with_a_copy();
        Player next(Way::keys, desktop, closed.store);
        closed.store->feels(MoodyStore::Mood::refuses_reading);
        next.press(ParksButton::yes);
        REQUIRE(next.parks().waiting());
        closed.store->feels(MoodyStore::Mood::fine);
        if (now_there.empty())
            closed.store->remove(mine);
        else
            closed.store->write(mine, now_there);
        next.press(ParksButton::yes);
        REQUIRE_FALSE(next.parks().visible());
        CHECK(next.session->park() == closed.built);
        CHECK(next.parks().entry().empty());
        CHECK(next.parks().unsaved(closed.built));
        next.open_parks();
        next.press(ParksButton::save);
        REQUIRE(next.parks().page() == ParksPage::name);
        next.press(ParksButton::keep);
        next.touch.frames(2);
        CHECK_FALSE(next.parks().unsaved(closed.built));
        CHECK(skatepark::load_park(*closed.store, next.parks().entry()).kept.park == closed.built);
        if (!now_there.empty())
            CHECK(closed.store->read(mine) == now_there);
    }
}

TEST_CASE("After GO ON waited, the next BUILD and the next start still go on with the saved park" *
          doctest::test_suite("long")) {
    for (const bool closes : {false, true}) {
        CAPTURE(closes);
        const auto closed = closed_with_a_copy();
        const auto text = closed.store->read(skatepark::unsaved_entry);
        auto next = std::make_unique<Player>(Way::keys, desktop, closed.store);
        closed.store->feels(MoodyStore::Mood::refuses_reading);
        next->press(ParksButton::yes);
        REQUIRE(next->parks().waiting());
        next->touch.frames(60 * 5);
        if (closes) {
            next.reset();
            closed.store->feels(MoodyStore::Mood::fine);
            CHECK(closed.store->read(skatepark::unsaved_entry) == text);
            next = std::make_unique<Player>(Way::keys, desktop, closed.store);
        } else {
            next->press(ParksButton::no);
            REQUIRE_FALSE(next->parks().visible());
            closed.store->feels(MoodyStore::Mood::fine);
            CHECK(closed.store->read(skatepark::unsaved_entry) == text);
            next->tap(Key::b);
        }
        REQUIRE(next->parks().visible());
        REQUIRE(next->parks().page() == ParksPage::question);
        CHECK(next->parks().told().find("Go on with") != std::string::npos);
        next->press(ParksButton::yes);
        CHECK(next->session->park() == closed.built);
        CHECK(next->parks().entry() == mine);
        CHECK(next->parks().told().find("could not be read") == std::string::npos);
    }
}

TEST_CASE("A preview and a session without a store offer nothing and write nothing") {
    const auto closed = closed_while_building();
    const auto text = closed.store->read(skatepark::unsaved_entry);
    auto guide = Player::memory(closed.store);
    guide->silent = true;
    for (const auto &memory : {guide, std::shared_ptr<kinetra_lab::GuideMemory>{}}) {
        const auto session = skatepark::create_session(field(), field_start, memory);
        kinetra_lab::testing::TouchSession touch{*session, {}};
        touch.camera.viewport = desktop;
        touch.frames(5);
        CHECK_FALSE(session->parks().visible());
    }
    CHECK(closed.store->read(skatepark::unsaved_entry) == text);
}

TEST_CASE("The offer stays on the screen, apart, and has a card, with the longest name too") {
    const auto closed = closed_while_building(Way::keys, std::string(60, 'W'));
    for (const Vec2 viewport : screens)
        for (const auto way : {Way::finger, Way::mouse}) {
            CAPTURE(viewport.x);
            Player player(way, viewport, closed.store);
            REQUIRE(player.parks().visible());
            const auto &picture = player.picture();
            CHECK(picture.panel.left() >= 0);
            CHECK(picture.panel.right() <= viewport.x);
            CHECK(picture.panel.top() >= kinetra::SettingsOverlay::toolbar_height);
            CHECK(picture.panel.bottom() <= viewport.y);
            CHECK(picture.cells.size() == 3);
            for (std::size_t each = 0; each < picture.cells.size(); ++each) {
                const auto &cell = picture.cells[each];
                CHECK_FALSE(kinetra_lab::testing::covers(cell.rect, picture.told));
                CHECK(cell.rect.size.y >= 44);
                CHECK(cell.card == "skatepark.parks.unsaved");
                CHECK(player.touch.shows(cell.card));
                for (std::size_t other = 0; other < each; ++other)
                    CHECK_FALSE(kinetra_lab::testing::covers(cell.rect, picture.cells[other].rect));
            }
            for (const auto &words : picture.words)
                CHECK(words.at.y <= picture.told.bottom());
            CHECK(player.session->cards().find("skatepark.parks.unsaved") != nullptr);
        }
}

TEST_CASE("An undo back to the saved park takes the copy away, and the next change brings it back") {
    auto store = std::make_shared<MoodyStore>();
    Player player(Way::keys, desktop, store);
    player.build_something();
    player.touch.frames(1);
    REQUIRE(copied(*store));
    for (int undone = 0; undone < 60 && player.session->park() != field(); ++undone)
        player.tap(Key::u);
    REQUIRE(player.session->park() == field());
    player.touch.frames(1);
    CHECK_FALSE(copied(*store));
    player.build_something();
    const auto built = player.session->park();
    player.session.reset();
    const skatepark::UnsavedPark next(store, false);
    REQUIRE(next.waiting());
    CHECK(next.waiting()->file.kept.park == built);
}

TEST_CASE("Choosing to open another park without saving keeps the copy when that park cannot be opened") {
    auto store = std::make_shared<MoodyStore>();
    store->write(mine, skatepark::write_park(kept_field("Mine", 1)).text);
    Player player(Way::keys, desktop, store);
    player.build_something();
    const auto built = player.session->park();
    player.open_parks();
    player.choose(mine);
    store->write(mine, "{");
    player.press(ParksButton::open);
    REQUIRE(player.parks().page() == ParksPage::question);
    player.press(ParksButton::other);
    player.touch.frames(5);
    CHECK(player.session->park() == built);
    player.session.reset();
    const skatepark::UnsavedPark next(store, false);
    REQUIRE(next.waiting());
    CHECK(next.waiting()->file.kept.park == built);
}

TEST_CASE("A park goes on over several closed sessions and still saves to the same park") {
    const auto closed = closed_while_building();
    for (int start = 0; start < 3; ++start) {
        CAPTURE(start);
        Player next(Way::keys, desktop, closed.store);
        REQUIRE(next.parks().visible());
        next.press(ParksButton::yes);
        CHECK(next.session->park() == closed.built);
    }
    Player last(Way::keys, desktop, closed.store);
    last.press(ParksButton::yes);
    last.build_something(5);
    const auto built = last.session->park();
    last.open_parks();
    last.press(ParksButton::save);
    last.touch.frames(1);
    CHECK(skatepark::load_park(*closed.store, mine).kept.park == built);
    CHECK_FALSE(copied(*closed.store));
}

TEST_CASE("After a save the list of parks no longer says that what is not saved cannot be kept") {
    auto store = std::make_shared<MoodyStore>();
    store->write(mine, skatepark::write_park(kept_field("Mine", 1)).text);
    Player player(Way::keys, desktop, store);
    player.open_parks();
    player.choose(mine);
    player.press(ParksButton::open);
    store->feels(MoodyStore::Mood::full);
    player.build_something();
    player.open_parks();
    REQUIRE(player.parks().told().find("no room") != std::string::npos);
    store->feels(MoodyStore::Mood::fine);
    player.press(ParksButton::save);
    REQUIRE_FALSE(player.parks().unsaved(player.session->park()));
    player.press(ParksButton::back);
    player.touch.frames(5);
    player.open_parks();
    CHECK(player.parks().told().find("no room") == std::string::npos);
}

TEST_CASE("The list of parks says that an unread copy keeps this park from being kept, and the copy stays") {
    const auto closed = closed_while_building();
    const auto text = closed.store->read(skatepark::unsaved_entry);
    closed.store->feels(MoodyStore::Mood::refuses_reading);
    Player next(Way::keys, desktop, closed.store);
    CHECK_FALSE(next.parks().visible());
    next.build_something();
    next.open_parks();
    CHECK(next.parks().told().find("could not be read") != std::string::npos);
    next.press(ParksButton::back);
    CHECK(next.session->build().open());
    next.session.reset();
    closed.store->feels(MoodyStore::Mood::fine);
    CHECK(closed.store->read(skatepark::unsaved_entry) == text);
    Player last(Way::keys, desktop, closed.store);
    REQUIRE(last.parks().visible());
    last.press(ParksButton::yes);
    CHECK(last.session->park() == closed.built);
}

TEST_CASE("A copy too large to draw is refused, stays until it is thrown away, and the lab goes on") {
    const auto store = store_with_a_copy_too_large_to_draw("Hills");
    Player player(Way::keys, desktop, store);
    REQUIRE(player.parks().page() == ParksPage::question);
    REQUIRE(player.offers(ParksButton::yes));
    player.press(ParksButton::yes);
    REQUIRE(player.parks().visible());
    CHECK(player.parks().told() ==
          "\"Hills\" has more shapes than a phone can draw, so it cannot be opened.");
    CHECK(player.session->park() == field());
    CHECK(copied(*store));
    player.press(ParksButton::other);
    CHECK_FALSE(copied(*store));
    player.tap(Key::b);
    CHECK(player.session->build().open());
}

TEST_CASE("A park built full beside a hill comes back after a store that fails, still full, and opens again" *
          doctest::test_suite("long")) {
    constexpr auto kind = skatepark::PartKind::funbox;
    const auto saved = beside_a_hill_with_room_for_one(kind);
    const auto store = std::make_shared<MoodyStore>();
    store->write(mine, skatepark::write_park({"Mine", saved, free_corner}).text);
    const auto offers = skatepark::parts_on_offer();
    const int tool =
        1 + static_cast<int>(std::ranges::find(offers, kind, &skatepark::Part::kind) - offers.begin());
    const auto opens = [&](Player &player) {
        player.open_parks();
        player.choose(mine);
        player.press(ParksButton::open);
        REQUIRE_FALSE(player.parks().visible());
    };
    skatepark::Park built;
    {
        Player player(Way::keys, desktop, store);
        opens(player);
        REQUIRE(player.session->park() == saved);
        player.build_something(tool);
        built = player.session->park();
        REQUIRE(built.size() == saved.size() + 1);
    }
    Player next(Way::keys, desktop, store);
    REQUIRE(next.parks().page() == ParksPage::question);
    store->feels(MoodyStore::Mood::refuses_reading);
    next.press(ParksButton::yes);
    REQUIRE(next.parks().told().find("try again") != std::string::npos);
    store->feels(MoodyStore::Mood::fine);
    next.press(ParksButton::yes);
    REQUIRE_FALSE(next.parks().visible());
    CHECK(next.session->park() == built);

    while (static_cast<int>(next.session->build().tool()) != tool)
        next.tap(Key::e);
    int full = 0;
    for (int tries = 0; tries < 60; ++tries) {
        full += next.session->build().told().message.find("the park is full") != std::string::npos;
        next.tap(Key::space);
        next.tap(tries % 7 < 4 ? Key::up : Key::left);
    }
    CHECK(full > 0);
    CHECK(next.session->park() == built);

    next.open_parks();
    CHECK(next.parks().entry() == mine);
    next.press(ParksButton::save);
    next.touch.frames(1);
    CHECK_FALSE(copied(*store));
    CHECK(store->entries().size() == 1);
    Player last(Way::keys, desktop, store);
    opens(last);
    CHECK(last.session->park() == built);
}

TEST_CASE("While GO ON waits for the saved park, GIF beside a resting finger saves one and answers nothing") {
    constexpr auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);
    const auto closed = closed_with_a_copy();
    const auto text = closed.store->read(skatepark::unsaved_entry);
    Player next(Way::finger, small_phone, closed.store);
    closed.store->feels(MoodyStore::Mood::refuses_reading);
    next.press(ParksButton::yes);
    const auto told = next.parks().told();
    REQUIRE(told.find("try again") != std::string::npos);
    REQUIRE_FALSE(next.guide->gif->take());
    for (const auto resting : {ParksButton::yes, ParksButton::other, ParksButton::no}) {
        CAPTURE(static_cast<int>(resting));
        next.touch.input.touch_down(1, next.cell({resting}).rect.center());
        next.touch.frames(2);
        next.touch.input.touch_tap(2, gif.center());
        int asked = 0;
        for (int frame = 0; frame < 4; ++frame) {
            next.touch.frames(1);
            asked += next.guide->gif->take();
        }
        CHECK(asked == 1);
        next.touch.input.touch_move(1, {small_phone.x / 2, small_phone.y - 4});
        next.touch.frames(2);
        next.touch.input.touch_up(1);
        next.touch.frames(2);
        CHECK_FALSE(next.guide->gif->take());
        REQUIRE(next.parks().visible());
        CHECK(next.parks().told() == told);
    }
    CHECK(next.session->park() == field());
    closed.store->feels(MoodyStore::Mood::fine);
    CHECK(closed.store->read(skatepark::unsaved_entry) == text);
    next.press(ParksButton::yes);
    CHECK(next.session->park() == closed.built);
}

TEST_CASE("A copy of a saved park whose floor the grass hides goes on as a new park, and that file stays") {
    const auto closed = closed_with_a_copy();
    const auto hidden = skatepark::testing::file_with_a_hidden_floor("Mine");
    closed.store->write(mine, hidden);
    REQUIRE(skatepark::load_park(*closed.store, mine).message == skatepark::testing::hidden_floor_told);
    Player next(Way::finger, phone, closed.store);
    REQUIRE(next.parks().page() == ParksPage::question);
    next.press(ParksButton::yes);
    CHECK_FALSE(next.parks().visible());
    CHECK(next.session->park() == closed.built);
    next.open_parks();
    CHECK(next.parks().entry().empty());
    next.press(ParksButton::save);
    next.touch.frames(1);
    CHECK_FALSE(next.parks().unsaved(closed.built));
    CHECK(closed.store->read(mine) == hidden);
    REQUIRE(next.parks().entry() != mine);
    CHECK(skatepark::load_park(*closed.store, next.parks().entry()).kept.park == closed.built);
    CHECK_FALSE(copied(*closed.store));
}
