#include "kinetra_lab/testing/touch_session.h"
#include "parks_helpers.h"

#include "skatepark/offers.h"
#include "skatepark/presentation/build_mode.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/parks_screen.h"
#include "skatepark/presentation/session.h"

#include <kinetra/runtime/settings_view.h>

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
using skatepark::testing::field_start;
using skatepark::testing::kept_field;
using skatepark::testing::MoodyStore;

namespace {

constexpr Vec2 desktop{1280, 800}, phone{390, 844}, phone_on_its_side{844, 390}, small_phone{320, 568};
constexpr std::array screens{desktop, phone, phone_on_its_side, small_phone};

enum class Way { keys, pad, mouse, finger };
constexpr std::array ways{Way::keys, Way::pad, Way::mouse, Way::finger};

struct Player {
    explicit Player(Way by = Way::keys, Vec2 viewport = desktop,
                    std::shared_ptr<MoodyStore> kept = std::make_shared<MoodyStore>())
        : way(by), store(std::move(kept)), guide(memory(store)),
          session(skatepark::create_session(field(), field_start, guide)), touch{*session, {}} {
        touch.camera.viewport = viewport;
        touch.frames();
        tap(Key::b);
    }

    static std::shared_ptr<kinetra_lab::GuideMemory> memory(const std::shared_ptr<MoodyStore> &store) {
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->store = store;
        return guide;
    }

    const skatepark::ParksScreen &parks() const { return session->parks(); }
    const skatepark::ParksPicture &picture() const { return parks().picture(); }

    void tap(Key key) {
        touch.input.press(key);
        touch.frames(1);
        touch.input.release(key);
        touch.frames(1);
    }
    void point_and_press(Vec2 at) {
        if (way == Way::finger) {
            touch.input.touch_tap(7, at);
            touch.frames(2);
            return;
        }
        touch.input.move_to(at);
        touch.frames(2);
        touch.input.click();
        touch.frames(2);
    }
    const skatepark::ParksCell &cell(ParksPress press) const {
        const auto found = std::ranges::find(picture().cells, press, &skatepark::ParksCell::press);
        REQUIRE_MESSAGE(found != picture().cells.end(), "no such cell");
        return *found;
    }
    void press(ParksPress wanted) {
        REQUIRE(parks().visible());
        if (way == Way::mouse || way == Way::finger) {
            point_and_press(cell(wanted).rect.center());
            return;
        }
        const bool pad = way == Way::pad;
        for (int taps = 0; taps < 60 && parks().focus() != wanted; ++taps) {
            const auto &to = cell(wanted);
            const auto &on = cell(parks().focus().value());
            if (on.line != to.line)
                tap(on.line < to.line ? (pad ? Key::pad_down : Key::down) : (pad ? Key::pad_up : Key::up));
            else
                tap(on.rect.left() < to.rect.left() ? (pad ? Key::pad_right : Key::right)
                                                    : (pad ? Key::pad_left : Key::left));
        }
        REQUIRE(parks().focus() == wanted);
        tap(pad ? Key::pad_a : Key::enter);
    }
    void press(ParksButton button) { press(ParksPress{button}); }
    void name(std::string_view name) {
        REQUIRE(parks().page() == ParksPage::name);
        while (!parks().typed().empty())
            if (way == Way::keys)
                tap(Key::backspace);
            else
                press(ParksButton::erase);
        if (way == Way::keys) {
            touch.input.type(name);
            touch.frames(1);
            tap(Key::enter);
            return;
        }
        for (const char letter : name)
            if (letter == ' ')
                press(ParksButton::space);
            else
                press(ParksPress{ParksButton::letter,
                                 static_cast<std::size_t>(letter >= 'a' ? letter - 'a' + 'A' : letter)});
        press(ParksButton::keep);
    }
    void open_parks() {
        if (way == Way::keys) {
            tap(Key::p);
        } else {
            const auto at = static_cast<std::size_t>(
                std::ranges::find(skatepark::bar_actions, skatepark::BuildAction::parks) -
                skatepark::bar_actions.begin());
            if (way == Way::pad) {
                if (!session->build().focus()) {
                    tap(Key::pad_b);
                    tap(Key::pad_down);
                }
                while (session->build().focus()->index != at)
                    tap(Key::pad_right);
                tap(Key::pad_a);
            } else {
                point_and_press(session->build().layout().actions.at(at).center());
            }
        }
        REQUIRE(parks().visible());
        touch.frames(static_cast<int>(parks().shelf().parks().size()) + 2);
    }
    void choose(std::string_view entry) {
        const auto &all = parks().shelf().parks();
        const auto found = std::ranges::find(all, entry, &skatepark::ShelfPark::entry);
        const auto row = found == all.end() ? 0 : static_cast<std::size_t>(found - all.begin()) + 1;
        for (int page = 0; page < 40 && row < picture().first; ++page)
            press(ParksButton::up);
        for (int page = 0; page < 40 && row >= picture().first + picture().shown; ++page)
            press(ParksButton::down);
        press({ParksButton::park, row});
        CHECK(parks().selected() == (row == 0 ? "" : entry));
    }
    void build_something(int tool = 4) {
        if (parks().visible())
            press(ParksButton::back);
        const auto before = session->park();
        while (static_cast<int>(session->build().tool()) != tool)
            tap(Key::e);
        for (int tries = 0; tries < 60 && session->park() == before; ++tries) {
            tap(Key::space);
            tap(tries % 7 < 4 ? Key::up : Key::left);
        }
        REQUIRE(session->park() != before);
    }
    void leave() {
        touch.input.tap(Key::control);
        touch.frames(2);
        const auto &entries = session->explained().entries();
        const auto launcher =
            std::ranges::find(entries, "skatepark.settings.launcher", &kinetra::ui::ExplainEntry::card);
        REQUIRE(launcher != entries.end());
        const Vec2 at = launcher->rect.center();
        const auto used = std::exchange(way, way == Way::finger ? Way::finger : Way::mouse);
        point_and_press(at);
        way = used;
    }

    Way way;
    std::shared_ptr<MoodyStore> store;
    std::shared_ptr<kinetra_lab::GuideMemory> guide;
    std::unique_ptr<skatepark::RideSession> session;
    kinetra_lab::testing::TouchSession touch;
};

}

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
            player.name("Big Line 2");
            const std::string entry = "skatepark/scenes/big-line-2.json";
            CHECK(player.parks().entry() == entry);
            CHECK(player.parks().told() == "Saved \"Big Line 2\".");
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
            player.press(ParksButton::rename);
            player.name("Small Line");
            CHECK(player.parks().name() == "Small Line");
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
            CHECK(player.parks().shelf().parks().front().name == "Small Line");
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
        CHECK(skatepark::load_park(*player.store, "skatepark/scenes/mine.json").kept.park == built);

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
        player.press(ParksButton::cancel);
        CHECK(player.parks().page() == ParksPage::question);
        player.press(ParksButton::yes);
        player.name("Mine");
        CHECK(player.session->request() == kinetra::SessionRequest::menu);
        CHECK(player.store->read("skatepark/scenes/mine.json").has_value());
    }
}

TEST_CASE("The same name asks before it replaces a park, and another name with the same file name does not") {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        Player player(way, way == Way::finger ? phone : desktop);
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
    CHECK(player.parks().typed() == "Mine");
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
    player.touch.input.type(std::string(80, 'x'));
    player.touch.frames(1);
    CHECK(player.parks().typed() == "bcprgumh wasd ");
    CHECK(player.parks().told().find("as long as") != std::string::npos);
    player.tap(Key::enter);
    CHECK(player.parks().name() == "bcprgumh wasd");
    player.tap(Key::escape);
    CHECK_FALSE(player.parks().visible());
    CHECK(player.session->build().open());
    CHECK(player.session->build().tool() == tool);
    CHECK(player.session->park() == field());
    CHECK(player.session->request() == kinetra::SessionRequest::none);
}

TEST_CASE("A name begins with a capital on the letter pad, and an empty name is not taken") {
    Player player(Way::finger, phone);
    player.open_parks();
    player.press(ParksButton::save_as);
    CHECK(player.parks().typed() == "My park");
    for (const char letter : std::string("AB"))
        player.press(ParksPress{ParksButton::letter, static_cast<std::size_t>(letter)});
    player.press(ParksButton::space);
    player.press(ParksPress{ParksButton::letter, 'C'});
    CHECK(player.parks().typed() == "Ab C");
    for (int each = 0; each < 4; ++each)
        player.press(ParksButton::erase);
    CHECK(player.parks().typed().empty());
    player.press(ParksButton::keep);
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(player.parks().told() == "A park needs a name.");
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
