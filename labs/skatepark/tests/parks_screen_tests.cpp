#include "parks_player.h"

#include "skatepark/offers.h"
#include "skatepark/presentation/build_mode.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/parks_screen.h"
#include "skatepark/presentation/session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/ui/touch_target.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using skatepark::ParksButton;
using skatepark::ParksPage;
using skatepark::ParksPress;
using skatepark::testing::field;
using skatepark::testing::kept_field;
using skatepark::testing::MoodyStore;
using namespace skatepark::testing;
using Player = skatepark::testing::ParksPlayer;

TEST_CASE("Every way of operating saves, opens again, renames, copies and removes a park" *
          doctest::test_suite("long")) {
    for (const auto way : ways)
        for (const Vec2 viewport : {way == Way::finger ? phone : desktop, phone_on_its_side}) {
            CAPTURE(static_cast<int>(way));
            CAPTURE(viewport.x);
            Player player(way, viewport);
            player.build_something();
            const auto built = player.session->park();
            const auto start = player.session->build().start();
            player.open_parks();
            player.press(ParksButton::save);
            player.name("Big line 2");
            const std::string name = player.types() ? "Big line 2" : "Park 1";
            const std::string entry =
                player.types() ? "skatepark/scenes/big-line-2.json" : "skatepark/scenes/park-1.json";
            CHECK(player.parks().entry() == entry);
            CHECK(player.parks().told() == "Saved \"" + name + "\".");
            CHECK_FALSE(player.parks().unsaved(built));

            player.choose("");
            player.press(ParksButton::open);
            CHECK_FALSE(player.parks().visible());
            CHECK(player.session->build().open());
            CHECK(player.session->park() == field());

            player.open_parks();
            player.choose(entry);
            player.press(ParksButton::open);
            CHECK(player.session->park() == built);
            CHECK(player.session->build().start().place.x == start.place.x);
            CHECK(player.session->build().start().place.y == start.place.y);
            CHECK(player.session->build().start().turn == start.turn);

            player.open_parks();
            player.choose(entry);
            CHECK(player.offers(ParksButton::rename) == player.types());
            if (player.types())
                player.press(ParksButton::rename);
            player.name("Small line");
            const std::string kept = player.types() ? "Small line" : name;
            CHECK(player.parks().name() == kept);
            player.press(ParksButton::copy);
            CHECK(player.parks().shelf().parks().size() == 2);
            const auto copy = player.parks().selected();
            CHECK(copy != entry);
            player.press(ParksButton::remove);
            CHECK(player.parks().shelf().parks().size() == 2);
            player.press(ParksButton::no);
            CHECK(player.parks().shelf().parks().size() == 2);
            player.press(ParksButton::remove);
            player.press(ParksButton::yes);
            REQUIRE(player.parks().shelf().parks().size() == 1);
            CHECK(player.parks().shelf().parks().front().name == kept);
            CHECK_FALSE(player.store->read(copy).has_value());
            player.press(ParksButton::back);
            CHECK_FALSE(player.parks().visible());
            CHECK(player.session->build().open());
        }
}

TEST_CASE("A saved park is there in the next run, with the same solids and start") {
    const auto store = std::make_shared<MoodyStore>();
    skatepark::Park built;
    skatepark::Spot start;
    {
        Player player(Way::keys, desktop, store);
        player.build_something();
        player.open_parks();
        player.press(ParksButton::save);
        player.name("Street");
        built = player.session->park();
        start = player.session->build().start();
    }
    Player later(Way::keys, desktop, store);
    later.open_parks();
    later.choose("skatepark/scenes/street.json");
    later.press(ParksButton::open);
    CHECK(later.session->park() == built);
    CHECK(later.session->build().start().place.x == start.place.x);
    CHECK(later.session->place().parts.size() == built.size());
    CHECK(later.session->model().triangles() == skatepark::ParkModel(built).triangles());
    later.tap(Key::b);
    CHECK_FALSE(later.session->build().open());
    const auto board = later.session->rider().state().board.position;
    CHECK(kinetra::distance(Vec2{board.x, board.y}, start.place) < 0.5f);
    CHECK_FALSE(later.session->build().tools().empty());
    later.tap(Key::b);
    later.tap(Key::u);
    CHECK(later.session->park() == built);
}

TEST_CASE("Opening another park or leaving asks first when something is not saved, and nothing is lost") {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        Player player(way, way == Way::finger ? phone : desktop);
        player.store->write("skatepark/scenes/other.json",
                            skatepark::write_park(kept_field("Other", 2)).text);
        player.build_something();
        const auto built = player.session->park();
        player.open_parks();
        player.choose("skatepark/scenes/other.json");
        player.press(ParksButton::open);
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::no);
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.session->park() == built);

        player.press(ParksButton::open);
        player.press(ParksButton::yes);
        player.name("Mine");
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == field(2));
        const std::string mine =
            player.types() ? "skatepark/scenes/mine.json" : "skatepark/scenes/park-1.json";
        CHECK(skatepark::load_park(*player.store, mine).kept.park == built);

        player.build_something();
        const auto again = player.session->park();
        player.leave();
        CHECK(player.session->request() == kinetra::SessionRequest::none);
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::no);
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == again);
        CHECK(player.session->request() == kinetra::SessionRequest::none);
        player.leave();
        player.press(ParksButton::yes);
        CHECK(player.session->request() == kinetra::SessionRequest::menu);
        CHECK(skatepark::load_park(*player.store, "skatepark/scenes/other.json").kept.park == again);
    }
}

TEST_CASE("Leaving from WATCH asks about the unsaved park too, and nothing is lost") {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        Player player(way, way == Way::finger ? phone : desktop);
        player.build_something();
        const auto built = player.session->park();
        const auto watch = [&] {
            player.session->open_watch();
            player.touch.frames(5);
            REQUIRE(player.session->watch());
        };
        player.tap(Key::b);
        REQUIRE_FALSE(player.session->build().open());
        watch();
        player.leave();
        CHECK(player.session->request() == kinetra::SessionRequest::none);
        CHECK_FALSE(player.session->watch());
        REQUIRE(player.parks().visible());
        REQUIRE(player.parks().page() == ParksPage::question);
        player.session->open_watch();
        CHECK_FALSE(player.session->watch());
        player.press(ParksButton::no);
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == built);
        CHECK(player.session->request() == kinetra::SessionRequest::none);

        watch();
        player.leave();
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::yes);
        player.name("Mine");
        CHECK(player.session->request() == kinetra::SessionRequest::menu);
        const std::string mine =
            player.types() ? "skatepark/scenes/mine.json" : "skatepark/scenes/park-1.json";
        CHECK(skatepark::load_park(*player.store, mine).kept.park == built);
    }
}

TEST_CASE("Without a change nobody is asked, and leaving without saving keeps the file as it was") {
    Player calm;
    calm.leave();
    CHECK(calm.session->request() == kinetra::SessionRequest::menu);

    Player player;
    player.build_something();
    player.tap(Key::b);
    REQUIRE_FALSE(player.session->build().open());
    player.leave();
    CHECK(player.session->request() == kinetra::SessionRequest::none);
    REQUIRE(player.parks().visible());
    player.press(ParksButton::other);
    CHECK(player.session->request() == kinetra::SessionRequest::menu);
    CHECK(player.store->entries().empty());

    Player undone;
    undone.build_something();
    undone.tap(Key::u);
    REQUIRE(undone.session->park() == field());
    undone.leave();
    CHECK(undone.session->request() == kinetra::SessionRequest::menu);
}

TEST_CASE("The question before leaving also comes while the list is open or a name is typed") {
    for (const bool naming : {false, true}) {
        Player player;
        player.build_something();
        player.open_parks();
        if (naming)
            player.press(ParksButton::save);
        player.leave();
        CHECK(player.session->request() == kinetra::SessionRequest::none);
        CHECK(player.parks().page() == ParksPage::question);
        player.press(ParksButton::yes);
        player.tap(Key::escape);
        CHECK(player.parks().page() == ParksPage::question);
        player.press(ParksButton::yes);
        player.name("Mine");
        CHECK(player.session->request() == kinetra::SessionRequest::menu);
        CHECK(player.store->read("skatepark/scenes/mine.json").has_value());
    }
}

TEST_CASE("The same name asks before it replaces a park, and another name with the same file name does not") {
    for (const auto way : {Way::keys, Way::mouse}) {
        CAPTURE(static_cast<int>(way));
        Player player(way);
        const std::string entry = "skatepark/scenes/my-line.json";
        const auto text = skatepark::write_park(kept_field("My Line", 1)).text;
        player.store->write(entry, text);
        player.store->write("skatepark/scenes/line-2.json",
                            skatepark::write_park(kept_field("line-2", 1)).text);
        player.build_something();
        player.open_parks();
        player.press(ParksButton::save);
        player.name("My Line");
        REQUIRE(player.parks().page() == ParksPage::question);
        CHECK(player.store->read(entry) == text);
        player.press(ParksButton::no);
        REQUIRE(player.parks().page() == ParksPage::name);
        CHECK(player.parks().typed() == "My Line");
        CHECK(player.store->read(entry) == text);
        player.name("Line 2");
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.parks().entry() == "skatepark/scenes/line-2-2.json");
        player.press(ParksButton::save_as);
        player.name("My Line");
        player.press(ParksButton::yes);
        CHECK(player.parks().entry() == entry);
        CHECK(skatepark::load_park(*player.store, entry).kept.park == player.session->park());
        CHECK(player.parks().shelf().parks().size() == 3);
    }
}

TEST_CASE(
    "Broken, newer and deeply nested files show their message and go only when the player removes them") {
    Player player;
    player.store->write("skatepark/scenes/a.json", "{");
    player.store->write("skatepark/scenes/b.json", skatepark::testing::newer_park("Future"));
    player.store->write("skatepark/scenes/c.json", skatepark::testing::deeply_nested("format"));
    player.store->write("skatepark/scenes/d.json", skatepark::testing::deeply_nested("version"));
    player.open_parks();
    REQUIRE(player.parks().shelf().parks().size() == 4);
    for (const auto *entry : {"a", "b", "c", "d"}) {
        player.choose("skatepark/scenes/" + std::string(entry) + ".json");
        CHECK(player.parks().focus() == ParksPress{ParksButton::remove});
        for (const auto button : {ParksButton::open, ParksButton::rename, ParksButton::copy}) {
            CHECK_FALSE(player.cell({button}).usable);
            player.press(button);
            CHECK(player.parks().page() == ParksPage::list);
            CHECK(player.parks().told().size() > 20);
        }
    }
    player.choose("skatepark/scenes/b.json");
    CHECK(player.parks().told().find("newer version") != std::string::npos);
    CHECK(player.store->entries().size() == 4);
    player.press(ParksButton::remove);
    player.press(ParksButton::yes);
    CHECK_FALSE(player.store->read("skatepark/scenes/b.json").has_value());
    CHECK(player.store->entries().size() == 3);
}

TEST_CASE("The park that comes with Skatepark cannot be renamed, removed or saved over") {
    Player player;
    player.open_parks();
    CHECK(std::ranges::none_of(player.picture().words, &skatepark::ParksWords::refused));
    CHECK_FALSE(player.cell({ParksButton::rename}).usable);
    CHECK_FALSE(player.cell({ParksButton::remove}).usable);
    CHECK_FALSE(player.cell({ParksButton::save}).usable);
    player.press(ParksButton::remove);
    CHECK(player.parks().page() == ParksPage::list);
    player.press(ParksButton::copy);
    CHECK(player.parks().shelf().parks().front().name == "Standard park copy");
    player.press(ParksButton::rename);
    player.name("Standard park");
    CHECK(player.parks().page() == ParksPage::name);
    player.tap(Key::escape);
    player.build_something();
    player.open_parks();
    player.press(ParksButton::save);
    player.name("Standard park");
    CHECK(player.parks().page() == ParksPage::name);
    player.name("Mine");
    player.choose("");
    player.press(ParksButton::open);
    CHECK(player.session->park() == field());
}

TEST_CASE("A full or refusing disk says so, and the park stays in the builder and in its file") {
    for (const auto mood : {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing}) {
        Player player;
        player.build_something();
        const auto built = player.session->park();
        player.open_parks();
        player.store->feels(mood);
        player.press(ParksButton::save);
        player.name("Mine");
        CHECK(player.parks().page() == ParksPage::name);
        CHECK(player.parks().typed() == "Mine");
        CHECK(player.parks().told().size() > 20);
        CHECK(player.parks().unsaved(built));
        player.store->feels(MoodyStore::Mood::fine);
        player.press(ParksButton::keep);
        CHECK_FALSE(player.parks().unsaved(built));
        const auto entry = player.parks().entry();
        const auto text = player.store->read(entry);

        player.build_something();
        const auto more = player.session->park();
        player.store->feels(mood);
        player.leave();
        player.press(ParksButton::yes);
        CHECK(player.session->request() == kinetra::SessionRequest::none);
        CHECK(player.parks().page() == ParksPage::question);
        CHECK(player.parks().told().size() > 20);
        CHECK(player.session->park() == more);
        CHECK(player.store->read(entry) == text);
        player.store->feels(MoodyStore::Mood::fine);
        player.press(ParksButton::yes);
        CHECK(player.session->request() == kinetra::SessionRequest::menu);
        CHECK(skatepark::load_park(*player.store, entry).kept.park == more);
    }
}

TEST_CASE("A file that cannot be removed or a folder that cannot be listed says so") {
    Player player;
    player.store->write("skatepark/scenes/mine.json", skatepark::write_park(kept_field("Mine")).text);
    player.store->feels(MoodyStore::Mood::refuses_removing);
    player.open_parks();
    player.choose("skatepark/scenes/mine.json");
    player.press(ParksButton::remove);
    player.press(ParksButton::yes);
    CHECK(player.parks().told().find("could not be removed") != std::string::npos);
    CHECK(player.parks().shelf().parks().size() == 1);
    player.press(ParksButton::back);
    player.store->feels(MoodyStore::Mood::refuses_listing);
    player.open_parks();
    CHECK(player.parks().told().find("could not be listed") != std::string::npos);
}

TEST_CASE("Removing the park in the builder leaves it there, not saved") {
    Player player;
    player.build_something();
    player.open_parks();
    player.press(ParksButton::save);
    player.name("Mine");
    player.press(ParksButton::remove);
    player.press(ParksButton::yes);
    CHECK(player.parks().unsaved(player.session->park()));
    CHECK(player.session->park() != field());
    player.press(ParksButton::save);
    CHECK(player.parks().offered() == "Mine");
    player.press(ParksButton::keep);
    CHECK(player.parks().entry() == "skatepark/scenes/mine.json");
}

TEST_CASE("Letters typed as a name do nothing else") {
    Player player;
    const auto tool = player.session->build().tool();
    player.open_parks();
    player.press(ParksButton::save_as);
    player.touch.input.type("bcprgumh wasd é");
    for (const auto key : {Key::b, Key::c, Key::p, Key::r, Key::g, Key::u, Key::m, Key::h, Key::w, Key::a,
                           Key::s, Key::d, Key::space})
        player.tap(key);
    CHECK(player.parks().typed() == "bcprgumh wasd é");
    CHECK(player.parks().page() == ParksPage::name);
    player.tap(Key::backspace);
    CHECK(player.parks().typed() == "bcprgumh wasd ");
    player.touch.input.type(std::string(45, 'x'));
    player.touch.frames(1);
    CHECK(player.parks().typed() == "bcprgumh wasd " + std::string(45, 'x'));
    player.touch.input.type("\u516c");
    player.touch.frames(1);
    CHECK(player.parks().typed() == "bcprgumh wasd " + std::string(45, 'x'));
    CHECK(player.parks().told().find("as long as") != std::string::npos);
    for (int each = 0; each < 45; ++each)
        player.tap(Key::backspace);
    player.tap(Key::enter);
    CHECK(player.parks().name() == "bcprgumh wasd");
    player.tap(Key::escape);
    CHECK_FALSE(player.parks().visible());
    CHECK(player.session->build().open());
    CHECK(player.session->build().tool() == tool);
    CHECK(player.session->park() == field());
    CHECK(player.session->request() == kinetra::SessionRequest::none);
}

TEST_CASE("Without a keyboard every new park gets a name that no other has, and no question") {
    for (const auto way : {Way::pad, Way::finger}) {
        CAPTURE(static_cast<int>(way));
        Player player(way, way == Way::finger ? phone : desktop);
        const auto file = [](int number) { return "skatepark/scenes/x" + std::to_string(number) + ".json"; };
        player.store->write(file(1), skatepark::write_park(kept_field("Park 1")).text);
        player.store->write(file(2), skatepark::testing::newer_park("Park 2"));
        player.store->write("skatepark/scenes/park-3.json",
                            skatepark::write_park(kept_field("Not three")).text);
        player.open_parks();
        for (const auto *name : {"Park 3", "Park 4"}) {
            player.press(ParksButton::save_as);
            CHECK(player.parks().page() == ParksPage::list);
            CHECK(player.parks().name() == name);
            CHECK_FALSE(player.offers(ParksButton::rename));
        }
        CHECK(player.parks().shelf().parks().size() == 5);
        CHECK(skatepark::load_park(*player.store, "skatepark/scenes/park-3.json").kept.name == "Not three");
        CHECK(skatepark::load_park(*player.store, "skatepark/scenes/park-3-2.json").kept.name == "Park 3");
    }
}

TEST_CASE("RENAME is there for who has a keyboard, also after a finger or a controller was used") {
    Player player(Way::finger);
    player.open_parks();
    CHECK_FALSE(player.offers(ParksButton::rename));
    player.tap(Key::down);
    CHECK(player.offers(ParksButton::rename));
    player.tap(Key::pad_down);
    CHECK_FALSE(player.offers(ParksButton::rename));
    player.way = Way::mouse;
    player.touch.input.move_to({5, 5});
    player.touch.frames(2);
    player.press(ParksButton::copy);
    CHECK(player.offers(ParksButton::rename));
    player.press(ParksButton::rename);
    CHECK(player.parks().typed() == "Standard park copy");
}

TEST_CASE("A field left empty takes the name it shows, and a park is never renamed to nothing") {
    Player player;
    player.open_parks();
    player.press(ParksButton::save_as);
    CHECK(player.parks().offered() == "Park 1");
    CHECK(player.parks().typed().empty());
    CHECK(player.parks().told().find("Park 1") != std::string::npos);
    player.touch.input.type("   ");
    player.tap(Key::enter);
    CHECK(player.parks().name() == "Park 1");
    player.press(ParksButton::rename);
    CHECK(player.parks().typed() == "Park 1");
    player.name("  ");
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(player.parks().told() == "A park needs a name.");
    player.touch.input.type("AC");
    player.touch.frames(1);
    player.tap(Key::left);
    player.touch.input.type("B");
    player.touch.frames(1);
    player.tap(Key::enter);
    CHECK(player.parks().name() == "ABC");
}

TEST_CASE("Two names without Latin letters stay two parks, and rename and remove find the right one") {
    Player player;
    player.open_parks();
    for (const auto *name : {"\u516c\u5712", "\u30dc\u30a6\u30eb"}) {
        player.press(ParksButton::save_as);
        player.name(name);
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.parks().name() == name);
    }
    const auto second = player.parks().entry();
    REQUIRE(player.parks().shelf().parks().size() == 2);
    const auto &parks = player.parks().shelf().parks();
    const auto first = parks[0].entry == second ? parks[1].entry : parks[0].entry;
    const auto shown = [&](std::string_view name) {
        return std::ranges::find(player.picture().cells, name, &skatepark::ParksCell::label) !=
               player.picture().cells.end();
    };
    CHECK(shown("\u516c\u5712"));
    CHECK(shown("\u30dc\u30a6\u30eb"));
    player.choose(second);
    player.press(ParksButton::rename);
    player.name("\u5e83\u5834");
    CHECK(skatepark::load_park(*player.store, second).kept.name == "\u5e83\u5834");
    CHECK(skatepark::load_park(*player.store, first).kept.name == "\u516c\u5712");
    player.choose(first);
    player.press(ParksButton::remove);
    player.press(ParksButton::yes);
    CHECK_FALSE(player.store->read(first).has_value());
    CHECK(player.store->read(second).has_value());
}

TEST_CASE("A park with more shapes than a phone can draw is not opened" * doctest::test_suite("long")) {
    skatepark::Park crowd{{.kind = skatepark::PartKind::ground,
                           .surface = skatepark::Surface::asphalt,
                           .sizes = {{skatepark::Size::length, 200}, {skatepark::Size::width, 200}}}};
    auto bowl =
        *std::ranges::find(skatepark::parts_on_offer(), skatepark::PartKind::bowl, &skatepark::Part::kind);
    for (int across = 0; across < 9; ++across)
        for (int along = 0; along < 9; ++along) {
            bowl.place = {static_cast<float>(across - 4) * 20, static_cast<float>(along - 4) * 20};
            crowd.push_back(bowl);
        }
    REQUIRE(skatepark::ParkModel(crowd).triangles() > skatepark::most_park_triangles);
    Player player;
    const auto text = skatepark::write_park({"Crowd", crowd, {{-99, -99}, 0}});
    REQUIRE(text.message == "");
    player.store->write("skatepark/scenes/crowd.json", text.text);
    player.open_parks();
    player.choose("skatepark/scenes/crowd.json");
    player.press(ParksButton::open);
    CHECK(player.parks().visible());
    CHECK(player.parks().told().find("more shapes") != std::string::npos);
    CHECK(player.session->park() == field());
}

TEST_CASE("A park built up to the limit opens again, saved or not" * doctest::test_suite("long")) {
    const auto offered = [](skatepark::PartKind kind) {
        return *std::ranges::find(skatepark::parts_on_offer(), kind, &skatepark::Part::kind);
    };
    skatepark::Park nearly{{.kind = skatepark::PartKind::ground,
                            .surface = skatepark::Surface::asphalt,
                            .sizes = {{skatepark::Size::length, 80}, {skatepark::Size::width, 80}}},
                           block({0, 0}, 14)};
    const auto funbox = offered(skatepark::PartKind::funbox);
    const auto add_while_it_fits = [&](skatepark::Part part, Vec2 place, Vec2 step, int most) {
        const auto each = skatepark::triangles_of(part);
        for (int count = 0; count < most; ++count, place = place + step) {
            if (skatepark::ParkModel(nearly).triangles() + each + skatepark::triangles_of(funbox) >
                skatepark::most_park_triangles)
                return;
            part.place = place;
            nearly.push_back(part);
        }
    };
    for (const float y : {-34.f, -24.f, 24.f, 34.f})
        add_while_it_fits(offered(skatepark::PartKind::bowl), {-32, y}, {13, 0}, 5);
    for (const float y : {-16.f, -11.f, 11.f, 16.f})
        add_while_it_fits(offered(skatepark::PartKind::quarter), {-32, y}, {13, 0}, 5);
    add_while_it_fits(offered(skatepark::PartKind::kicker), {34, -30}, {0, 3}, 20);
    REQUIRE(skatepark::park_problems(nearly).empty());
    const auto text = skatepark::write_park({"Nearly", nearly, {{-20, 0}, 0}});
    REQUIRE(text.message.empty());
    const std::string entry = "skatepark/scenes/nearly.json";
    const auto offers = skatepark::parts_on_offer();
    const auto funbox_tool = static_cast<std::size_t>(std::ranges::find(offers, funbox) - offers.begin()) + 1;
    const auto go = [](Player &player, Vec2 to) {
        const auto left = [&] { return kinetra::distance(player.session->build().marker(), to); };
        for (int round = 0; round < 4; ++round)
            for (const auto &[toward, back] :
                 {std::pair{Key::up, Key::down}, std::pair{Key::down, Key::up},
                  std::pair{Key::left, Key::right}, std::pair{Key::right, Key::left}})
                for (float before = left() + 1; left() > 0.1f && left() < before;) {
                    before = left();
                    player.tap(toward);
                    if (left() > before)
                        player.tap(back);
                }
        REQUIRE(left() < 0.1f);
    };
    for (const bool saved : {true, false}) {
        CAPTURE(saved);
        auto store = std::make_shared<MoodyStore>();
        store->write(entry, text.text);
        skatepark::Park built;
        {
            Player player(Way::keys, desktop, store);
            player.open_parks();
            player.choose(entry);
            player.press(ParksButton::open);
            REQUIRE(player.session->park() == nearly);
            while (player.session->build().tool() != funbox_tool)
                player.tap(Key::e);
            go(player, {0, 0});
            player.tap(Key::space);
            CHECK(player.session->park() == nearly);
            go(player, {-12, 0});
            player.tap(Key::space);
            built = player.session->park();
            REQUIRE(built.size() == nearly.size() + 1);
            if (saved) {
                player.open_parks();
                player.press(ParksButton::save);
            }
        }
        Player next(Way::keys, desktop, store);
        if (saved) {
            next.open_parks();
            next.choose(entry);
            next.press(ParksButton::open);
        } else {
            REQUIRE(next.parks().page() == ParksPage::question);
            next.press(ParksButton::yes);
        }
        CHECK(next.parks().told().find("more shapes") == std::string::npos);
        CHECK(next.session->park() == built);
    }
}

TEST_CASE("With many parks the list scrolls by wheel, finger, button and key, on every screen" *
          doctest::test_suite("long")) {
    for (const Vec2 viewport : screens) {
        CAPTURE(viewport.x);
        for (const auto way : ways) {
            Player player(way, viewport);
            for (int each = 10; each < 40; ++each)
                player.store->write("skatepark/scenes/park-" + std::to_string(each) + ".json",
                                    skatepark::write_park(kept_field("Park " + std::to_string(each))).text);
            player.open_parks();
            const auto shown = player.picture().shown;
            CHECK(shown >= 1);
            CHECK(shown < 31);
            player.choose("skatepark/scenes/park-39.json");
            CHECK(player.picture().first + shown == 31);
            player.press(ParksButton::back);
            player.open_parks();
            CHECK(player.picture().first == 0);
            if (way == Way::finger) {
                const auto middle = player.picture().list.center();
                player.touch.input.touch_down(3, middle);
                player.touch.frames(1);
                for (int each = 1; each <= 20; ++each) {
                    player.touch.input.touch_move(3, middle - Vec2{0, static_cast<float>(8 * each)});
                    player.touch.frames(1);
                }
                player.touch.input.touch_up(3);
                player.touch.frames(2);
                CHECK(player.picture().first >= 2);
                CHECK(player.parks().selected().empty());
            } else {
                player.touch.input.scroll(-1);
                player.touch.frames(2);
                CHECK(player.picture().first == 1);
                player.touch.input.scroll(1);
                player.touch.frames(2);
                CHECK(player.picture().first == 0);
            }
        }
    }
}

TEST_CASE("Everything stays on the screen, apart, and has a card, on every page and screen" *
          doctest::test_suite("long")) {
    const auto check = [](const Player &player, Vec2 viewport) {
        const auto &picture = player.picture();
        const auto inside = [](const kinetra::ui::Rect &out, const kinetra::ui::Rect &in) {
            return in.left() >= out.left() - 0.01f && in.right() <= out.right() + 0.01f &&
                   in.top() >= out.top() - 0.01f && in.bottom() <= out.bottom() + 0.01f;
        };
        CHECK(inside({{0, kinetra::SettingsOverlay::toolbar_height}, viewport}, picture.panel));
        CHECK(picture.panel.bottom() <= viewport.y);
        for (std::size_t each = 0; each < picture.cells.size(); ++each) {
            const auto &cell = picture.cells[each];
            CHECK(inside(picture.panel, cell.rect));
            CHECK_FALSE(kinetra_lab::testing::covers(cell.rect, picture.told));
            CHECK(cell.rect.size.y >= 20);
            for (std::size_t other = 0; other < each; ++other)
                CHECK_FALSE(kinetra_lab::testing::covers(cell.rect, picture.cells[other].rect));
            CHECK(player.touch.shows(cell.card));
            if (cell.press.button != ParksButton::park)
                CHECK(kinetra::ui::text_width(kinetra::ui::default_theme(), kinetra::ui::TextRole::body,
                                              cell.label) <= cell.rect.size.x - 2);
        }
        for (const auto &words : picture.words) {
            const float width = kinetra::ui::text_width(
                kinetra::ui::default_theme(),
                words.heading ? kinetra::ui::TextRole::heading : kinetra::ui::TextRole::body, words.text);
            CHECK(words.at.x + width <= picture.panel.right());
            CHECK(words.at.y >= picture.panel.top());
        }
        const auto &catalog = player.session->cards();
        for (const auto &entry : player.session->explained().entries())
            CHECK_MESSAGE(catalog.find(entry.card) != nullptr, entry.card);
    };
    for (const Vec2 viewport : screens)
        for (const auto way : {Way::finger, Way::mouse}) {
            CAPTURE(viewport.x);
            CAPTURE(static_cast<int>(way));
            Player player(way, viewport);
            player.store->write("skatepark/scenes/long.json",
                                skatepark::write_park(kept_field(std::string(60, 'W'), 1)).text);
            for (int each = 0; each < 12; ++each)
                player.store->write("skatepark/scenes/bad-" + std::to_string(each) + ".json", "{");
            player.build_something();
            player.open_parks();
            check(player, viewport);
            player.choose("skatepark/scenes/bad-3.json");
            check(player, viewport);
            player.choose("skatepark/scenes/long.json");
            check(player, viewport);
            player.press(ParksButton::open);
            check(player, viewport);
            player.press(ParksButton::other);
            player.open_parks();
            check(player, viewport);
            player.press(ParksButton::save_as);
            check(player, viewport);
            if (player.types())
                player.press(ParksButton::keep);
            check(player, viewport);
            player.press(ParksButton::remove);
            check(player, viewport);
        }
}

TEST_CASE("The settings panel and explain mode hold the parks, and no press reaches them behind it") {
    Player player(Way::mouse);
    player.open_parks();
    const auto at = player.cell({ParksButton::save_as}).rect.center();
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.point_and_press(at);
    CHECK(player.parks().page() == ParksPage::list);
    player.touch.tap_help();
    REQUIRE_FALSE(player.session->explaining());
    CHECK(player.parks().page() == ParksPage::list);
    player.point_and_press(at);
    CHECK(player.parks().page() == ParksPage::name);
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.touch.input.type("hidden");
    player.touch.frames(2);
    player.touch.tap_help();
    CHECK(player.parks().typed().empty());
}

TEST_CASE("GIF lies clear of the parks, and a press on it changes nothing in them on any page") {
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);
    for (const auto way : {Way::mouse, Way::finger})
        for (const Vec2 viewport : {desktop, phone, small_phone, Vec2{568, 320}}) {
            CAPTURE(int(way));
            CAPTURE(viewport.x);
            Player player(way, viewport);
            player.open_parks();
            const auto press_gif = [&] {
                const auto reach = kinetra::ui::touch_target(gif);
                for (const auto &cell : player.picture().cells) {
                    CAPTURE(cell.label);
                    CHECK_FALSE(kinetra_lab::testing::covers(cell.rect, reach));
                }
                const auto page = player.parks().page();
                const auto focus = player.parks().focus();
                const auto selected = player.parks().selected(), typed = player.parks().typed();
                const auto files = player.store->entries().size();
                const auto park = player.session->park();
                CHECK_FALSE(player.guide->gif->take());
                player.point_and_press(gif.center());
                CHECK(player.guide->gif->take());
                CHECK_FALSE(player.guide->gif->take());
                CHECK(player.parks().visible());
                CHECK(player.parks().page() == page);
                CHECK(player.parks().focus() == focus);
                CHECK(player.parks().selected() == selected);
                CHECK(player.parks().typed() == typed);
                CHECK(player.store->entries().size() == files);
                CHECK(player.session->build().open());
                CHECK(player.session->park() == park);
            };
            press_gif();
            if (way == Way::mouse) {
                player.press(ParksButton::save_as);
                REQUIRE(player.parks().page() == ParksPage::name);
                player.touch.input.type("Bowl");
                player.touch.frames(1);
                press_gif();
                CHECK(player.parks().typed() == "Bowl");
                player.press(ParksButton::cancel);
            }
            player.build_something();
            player.leave();
            REQUIRE(player.parks().page() == ParksPage::question);
            press_gif();
            CHECK(player.session->request() == kinetra::SessionRequest::none);
        }
}

TEST_CASE("F9 while a park's name is typed leaves the name as it is") {
    Player player;
    player.open_parks();
    player.press(ParksButton::save_as);
    player.touch.input.type("Bowl");
    player.touch.frames(1);
    player.tap(Key::f9);
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(player.parks().typed() == "Bowl");
    player.touch.input.type("s");
    player.touch.frames(1);
    CHECK(player.parks().typed() == "Bowls");
}

TEST_CASE("A park without any floor cannot be saved and says why, and it stays in the builder") {
    Player player;
    player.tap(Key::q);
    for (int each = 0; each < 40 && player.session->build().tool() != 0; ++each)
        player.tap(Key::q);
    REQUIRE(player.session->build().pointed().has_value());
    player.tap(Key::g);
    REQUIRE(player.session->park().empty());
    player.open_parks();
    player.press(ParksButton::save);
    player.press(ParksButton::keep);
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(player.parks().told().find("cannot be ridden") != std::string::npos);
    CHECK(player.store->entries().empty());
    player.tap(Key::escape);
    player.choose("");
    player.press(ParksButton::open);
    CHECK(player.parks().page() == ParksPage::question);
    player.press(ParksButton::other);
    CHECK(player.session->park() == field());
}

TEST_CASE("Once a refused save goes through, the list says it is saved and no longer that it was refused") {
    for (const auto mood : {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing}) {
        Player player;
        player.build_something();
        player.open_parks();
        player.store->feels(mood);
        player.press(ParksButton::save);
        player.name("Mine");
        REQUIRE(player.parks().page() == ParksPage::name);
        player.store->feels(MoodyStore::Mood::fine);
        player.press(ParksButton::keep);
        REQUIRE(player.parks().page() == ParksPage::list);
        REQUIRE(player.store->read("skatepark/scenes/mine.json").has_value());
        CHECK(player.parks().told() == "Saved \"Mine\".");
        CHECK(std::ranges::none_of(player.picture().words, &skatepark::ParksWords::refused));
    }
}

TEST_CASE("A list that could not be read once does not make the builder forget which park it holds") {
    Player player;
    const std::string mine = "skatepark/scenes/mine.json";
    player.build_something();
    player.open_parks();
    player.press(ParksButton::save);
    player.name("Mine");
    REQUIRE(player.parks().entry() == mine);
    player.press(ParksButton::back);
    player.store->feels(MoodyStore::Mood::refuses_listing);
    player.open_parks();
    CHECK_FALSE(player.parks().unsaved(player.session->park()));
    player.press(ParksButton::back);
    player.store->feels(MoodyStore::Mood::fine);

    player.build_something();
    const auto built = player.session->park();
    player.open_parks();
    CHECK(player.parks().entry() == mine);
    player.press(ParksButton::save);
    CHECK(player.parks().page() == ParksPage::list);
    CHECK(skatepark::load_park(*player.store, mine).kept.park == built);
    CHECK(player.store->entries().size() == 1);
}

TEST_CASE("RENAME refuses the name of every other park in the list, also of one that cannot be opened") {
    Player player;
    player.store->write("skatepark/scenes/future.json", skatepark::testing::newer_park("Future"));
    player.store->write("skatepark/scenes/mine.json", skatepark::write_park(kept_field("Mine")).text);
    player.store->write("skatepark/scenes/other.json", skatepark::write_park(kept_field("Other")).text);
    player.open_parks();
    player.choose("skatepark/scenes/mine.json");
    player.press(ParksButton::rename);
    for (const auto *taken : {"Other", "Future"}) {
        CAPTURE(taken);
        REQUIRE(player.parks().page() == ParksPage::name);
        player.name(taken);
        CHECK(player.parks().page() == ParksPage::name);
        CHECK(skatepark::load_park(*player.store, "skatepark/scenes/mine.json").kept.name == "Mine");
        if (player.parks().page() == ParksPage::list)
            player.press(ParksButton::rename);
    }
}

TEST_CASE(
    "Renaming or copying the park in the builder leaves its unsaved changes unsaved, for its own file") {
    Player player;
    const std::string street = "skatepark/scenes/street.json";
    player.store->write(street, skatepark::write_park(kept_field("Street", 1)).text);
    player.open_parks();
    player.choose(street);
    player.press(ParksButton::open);
    player.build_something();
    const auto built = player.session->park();
    REQUIRE(built != field(1));

    player.open_parks();
    player.press({ParksButton::park, 1});
    player.press(ParksButton::rename);
    player.name("Plaza");
    CHECK(player.parks().name() == "Plaza");
    CHECK(player.parks().unsaved(built));
    CHECK(skatepark::load_park(*player.store, street).kept.name == "Plaza");
    CHECK(skatepark::load_park(*player.store, street).kept.park == field(1));

    player.press(ParksButton::copy);
    const auto copy = player.parks().selected();
    REQUIRE(copy != street);
    CHECK(player.parks().entry() == street);
    CHECK(player.parks().unsaved(built));
    CHECK(player.session->park() == built);

    player.press(ParksButton::save);
    CHECK(player.parks().page() == ParksPage::list);
    CHECK(skatepark::load_park(*player.store, street).kept.name == "Plaza");
    CHECK(skatepark::load_park(*player.store, street).kept.park == built);
    CHECK(skatepark::load_park(*player.store, copy).kept.name == "Plaza copy");
    CHECK(skatepark::load_park(*player.store, copy).kept.park == field(1));

    player.choose(copy);
    player.press(ParksButton::remove);
    player.press(ParksButton::yes);
    CHECK(player.parks().entry() == street);
    CHECK_FALSE(player.parks().unsaved(built));
}

TEST_CASE("An open or a leave that was called off does not happen after a later save") {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        Player player(way, way == Way::finger ? phone : desktop);
        player.store->write("skatepark/scenes/other.json",
                            skatepark::write_park(kept_field("Other", 2)).text);
        player.build_something();
        const auto built = player.session->park();
        player.open_parks();
        player.choose("skatepark/scenes/other.json");
        player.press(ParksButton::open);
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::no);
        player.press(ParksButton::save);
        player.name("Mine");
        CHECK(player.parks().visible());
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.session->park() == built);

        player.build_something();
        const auto more = player.session->park();
        player.leave();
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::no);
        player.open_parks();
        player.press(ParksButton::save);
        CHECK(player.parks().visible());
        CHECK_FALSE(player.parks().unsaved(more));
        CHECK(player.session->park() == more);
        CHECK(player.session->request() == kinetra::SessionRequest::none);
    }
}

TEST_CASE("Saving first still opens the chosen park after another name or a replaced park") {
    for (const bool replaces : {false, true}) {
        CAPTURE(replaces);
        Player player;
        const std::string other = "skatepark/scenes/other.json", taken = "skatepark/scenes/taken.json";
        player.store->write(other, skatepark::write_park(kept_field("Other", 2)).text);
        const auto text = skatepark::write_park(kept_field("Taken", 1)).text;
        player.store->write(taken, text);
        player.build_something();
        const auto built = player.session->park();
        player.open_parks();
        player.choose(other);
        player.press(ParksButton::open);
        player.press(ParksButton::yes);
        player.name("Taken");
        REQUIRE(player.parks().page() == ParksPage::question);
        CHECK(player.session->park() == built);
        player.press(replaces ? ParksButton::yes : ParksButton::no);
        if (!replaces)
            player.name("Mine");
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == field(2));
        CHECK(player.parks().entry() == other);
        const std::string mine = "skatepark/scenes/mine.json";
        CHECK(skatepark::load_park(*player.store, replaces ? taken : mine).kept.park == built);
        CHECK((player.store->read(taken) == text) == !replaces);
        CHECK(skatepark::load_park(*player.store, other).kept.park == field(2));
    }
}

TEST_CASE("Changes that cannot be saved first keep the other park closed") {
    Player player;
    player.store->write("skatepark/scenes/other.json", skatepark::write_park(kept_field("Other", 2)).text);
    player.store->write("skatepark/scenes/street.json", skatepark::write_park(kept_field("Street", 1)).text);
    player.open_parks();
    player.choose("skatepark/scenes/street.json");
    player.press(ParksButton::open);
    player.build_something();
    const auto built = player.session->park();
    player.open_parks();
    player.choose("skatepark/scenes/other.json");
    player.press(ParksButton::open);
    player.store->feels(MoodyStore::Mood::full);
    player.press(ParksButton::yes);
    CHECK(player.parks().visible());
    CHECK(player.session->park() == built);
    CHECK(player.parks().unsaved(built));
    CHECK(skatepark::load_park(*player.store, "skatepark/scenes/street.json").kept.park == field(1));
}

TEST_CASE("A park from a newer version that took the place of the one in the builder is not saved over") {
    Player player;
    const std::string mine = "skatepark/scenes/mine.json";
    player.store->write(mine, skatepark::write_park(kept_field("Mine", 1)).text);
    player.open_parks();
    player.choose(mine);
    player.press(ParksButton::open);
    player.build_something();
    const auto built = player.session->park();
    const auto newer = skatepark::testing::newer_park("Mine");
    player.store->write(mine, newer);
    player.open_parks();
    player.press(ParksButton::save);
    CHECK(player.store->read(mine) == newer);
    CHECK(player.session->park() == built);
    CHECK(player.parks().unsaved(built));
    CHECK(player.parks().told().find("newer version") != std::string::npos);
}

TEST_CASE("UNDO after opening a park does not bring back what was built in the park before") {
    Player player;
    player.store->write("skatepark/scenes/other.json", skatepark::write_park(kept_field("Other", 2)).text);
    player.build_something();
    player.build_something(5);
    player.open_parks();
    player.choose("skatepark/scenes/other.json");
    player.press(ParksButton::open);
    player.press(ParksButton::other);
    REQUIRE(player.session->park() == field(2));
    for (int times = 0; times < 3; ++times)
        player.tap(Key::u);
    CHECK(player.session->park() == field(2));
    CHECK_FALSE(player.parks().unsaved(player.session->park()));
}

TEST_CASE("The ride on an opened park is the ride on that park from the start, whatever was ridden before") {
    const auto ride = [](kinetra_lab::testing::TouchSession &touch, const skatepark::RideSession &session) {
        const auto from = session.rider().state().ticks;
        touch.input.press(Key::w);
        std::vector<skatepark::RiderState> seen;
        for (int each = 0; each < 240; ++each) {
            touch.frames(1);
            auto state = session.rider().state();
            state.ticks -= from;
            seen.push_back(state);
        }
        touch.input.release(Key::w);
        return seen;
    };
    const auto kept = kept_field("Other", 2);

    Player player;
    player.store->write("skatepark/scenes/other.json", skatepark::write_park(kept).text);
    player.tap(Key::b);
    ride(player.touch, *player.session);
    player.tap(Key::b);
    player.open_parks();
    player.choose("skatepark/scenes/other.json");
    player.press(ParksButton::open);
    player.tap(Key::b);
    REQUIRE_FALSE(player.session->build().open());

    const auto fresh =
        skatepark::create_session(kept.park, kept.start, Player::memory(std::make_shared<MoodyStore>()));
    kinetra_lab::testing::TouchSession touch{*fresh, {}};
    touch.camera.viewport = desktop;
    for (int times = 0; times < 2; ++times) {
        touch.input.press(Key::b);
        touch.frames(1);
        touch.input.release(Key::b);
        touch.frames(1);
    }
    REQUIRE_FALSE(fresh->build().open());

    const auto opened = ride(player.touch, *player.session), expected = ride(touch, *fresh);
    CHECK(kinetra::distance(Vec2{expected.back().board.position.x, expected.back().board.position.y},
                            kept.start.place) > 1);
    CHECK((opened == expected));
}

TEST_CASE("The other riders ride the park that was opened, as they ride it in a new session") {
    const auto kept = kept_field("Other", 2);
    Player player(Way::keys, desktop, std::make_shared<MoodyStore>(), nullptr, 3);
    player.store->write("skatepark/scenes/other.json", skatepark::write_park(kept).text);
    player.tap(Key::b);
    player.touch.frames(30);
    REQUIRE(player.session->others().count() == 3);
    REQUIRE(player.session->others().rides(0).size() == 1);
    player.tap(Key::b);
    player.open_parks();
    player.choose("skatepark/scenes/other.json");
    player.press(ParksButton::open);
    player.tap(Key::b);
    REQUIRE_FALSE(player.session->build().open());

    const auto fresh = skatepark::create_session(kept.park, kept.start, {}, 3);
    kinetra_lab::testing::TouchSession touch{*fresh, {}};
    touch.camera.viewport = desktop;
    const auto &opened = player.session->others(), &expected = fresh->others();
    REQUIRE(opened.count() == 3);
    CHECK(opened.rides(0).size() == kept.park.size());
    player.touch.frames(60);
    while (expected.ticks() < opened.ticks())
        touch.frames(1);
    REQUIRE(expected.ticks() == opened.ticks());
    CHECK(opened.ticks() > 60);
    CHECK(opened.fingerprint() == expected.fingerprint());
}

TEST_CASE("A new park does not get the name of one that cannot be opened") {
    Player player;
    const std::string future = "skatepark/scenes/future.json";
    player.store->write(future, skatepark::testing::newer_park("Future"));
    const auto text = player.store->read(future);
    player.open_parks();
    player.press(ParksButton::save_as);
    player.name("Future");
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(player.parks().told().find("already have") != std::string::npos);
    CHECK(player.store->read(future) == text);
    CHECK(player.store->entries().size() == 1);
    player.name("Now");
    CHECK(player.parks().page() == ParksPage::list);
    CHECK(player.store->entries().size() == 2);
}

TEST_CASE("The question before a park is replaced names that park, also after a save was refused") {
    Player player;
    const std::string taken = "skatepark/scenes/taken.json";
    const auto text = skatepark::write_park(kept_field("Taken", 1)).text;
    player.store->write(taken, text);
    player.build_something();
    const auto built = player.session->park();
    player.open_parks();
    player.press(ParksButton::save);
    player.name("Taken");
    REQUIRE(player.parks().page() == ParksPage::question);
    const auto question = player.parks().told();
    CHECK(question.find("\"Taken\"") != std::string::npos);
    player.store->feels(MoodyStore::Mood::full);
    player.press(ParksButton::yes);
    CHECK(player.parks().told().find("no room") != std::string::npos);
    CHECK(player.store->read(taken) == text);
    player.store->feels(MoodyStore::Mood::fine);
    if (player.parks().page() == ParksPage::name)
        player.press(ParksButton::keep);
    REQUIRE(player.parks().page() == ParksPage::question);
    CHECK(player.parks().told() == question);
    CHECK(std::ranges::none_of(player.picture().words, &skatepark::ParksWords::refused));
    player.press(ParksButton::yes);
    CHECK(skatepark::load_park(*player.store, taken).kept.park == built);
}

TEST_CASE("Leaving asks about the unsaved changes, also when the parks cannot be listed") {
    Player player;
    player.build_something();
    player.leave();
    REQUIRE(player.parks().page() == ParksPage::question);
    const auto question = player.parks().told();
    CHECK(question.find("not saved") != std::string::npos);
    player.press(ParksButton::no);
    player.store->feels(MoodyStore::Mood::refuses_listing);
    player.leave();
    REQUIRE(player.parks().page() == ParksPage::question);
    CHECK(player.parks().told() == question);
    CHECK(std::ranges::none_of(player.picture().words, &skatepark::ParksWords::refused));
    CHECK(player.session->request() == kinetra::SessionRequest::none);
}
