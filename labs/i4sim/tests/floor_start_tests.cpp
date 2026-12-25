#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/presentation/detail/floor_desk.h"
#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/floor_panel.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/start_cards.h"
#include "i4sim/testing/failing_store.h"
#include "i4sim/testing/floor_screen.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/page_storage.h"

#include <doctest/doctest.h>
#include <kinetra/runtime/launcher.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;
using i4sim::testing::desktop;
using i4sim::testing::FailingStore;
using i4sim::testing::phone;
using i4sim::testing::Screen;
using kinetra::Key;
using kinetra_lab::testing::count_shown;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::unexplained;

namespace {
struct Hand {
    Vec2 viewport;
    bool touch{};
};
constexpr std::array hands{Hand{desktop, false}, Hand{desktop, true}, Hand{phone, false}, Hand{phone, true}};

std::shared_ptr<kinetra_lab::Store> memory_store() {
    return std::make_shared<kinetra_lab::MemoryStore>();
}

void keep_floor(const std::shared_ptr<kinetra_lab::Store> &store) {
    FloorFiles files(store);
    auto file = files.fresh(starting_floor("ANY"));
    REQUIRE(files.save(file, std::get<Edit>(delete_piece(*file.floor, {PieceKind::mover, 0})).floor));
}

std::vector<FloorFile> kept_in(const std::shared_ptr<kinetra_lab::Store> &store) {
    return FloorFiles(store).list().floors;
}
}

TEST_CASE("a changed floor is saved at once, listed after NEW FLOOR and opened again the same") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open_editor();
        CHECK(kept_in(store).empty());
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        auto kept = kept_in(store);
        REQUIRE(kept.size() == 1);
        CHECK(kept[0].floor->producers.size() == 3);
        screen.click("i4sim.editor.undo");
        CHECK(kept_in(store).at(0).floor->producers.size() == 4);
        screen.click("i4sim.editor.redo");
        kept = kept_in(store);
        CHECK(kept.at(0).floor->producers.size() == 3);
        screen.leave_editor();
        CHECK(screen.session->status() == "Loadscreen");
        CHECK(shows(*screen.session, "i4sim.screen.own"));
        CHECK(unexplained(*screen.session) == 0);
        screen.open("i4sim.screen.own");
        CHECK(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.floor.edit");
        CHECK(screen.editing());
        CHECK(shows(*screen.session, "i4sim.editor.problems"));
        CHECK(kept_in(store).at(0).text == kept[0].text);
    }
}

TEST_CASE("a floor nobody changed leaves nothing behind") {
    const auto store = memory_store();
    Screen screen(desktop, store);
    screen.open_editor();
    screen.leave_editor();
    CHECK_FALSE(shows(*screen.session, "i4sim.screen.own"));
    CHECK(store->entries().empty());
}

TEST_CASE("RUN runs your floor from the start screen, and BLUEPRINTS goes back to it") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        keep_floor(store);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.run");
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.input.tap(Key::control);
        screen.frames();
        screen.click("i4sim.settings.blueprints");
        CHECK(screen.session->status() == "Loadscreen");
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(shows(*screen.session, "i4sim.screen.own"));
    }
}

TEST_CASE("EDIT A COPY makes a floor of yours and leaves the shipped one alone") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        const auto scenes = catalog_cards(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR);
        REQUIRE(scenes[0].showcase);
        const auto shipped = load_blueprint(scenes[0].path);
        screen.open("i4sim.screen.scene");
        CHECK(unexplained(*screen.session) == 0);
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.rename"));
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.delete"));
        screen.click("i4sim.floor.copy");
        REQUIRE(screen.editing());
        CHECK(kept_in(store).empty());
        screen.click("i4sim.editor.mover");
        screen.click("i4sim.editor.delete");
        const auto kept = kept_in(store);
        REQUIRE(kept.size() == 1);
        CHECK(kept[0].name == "MY FLOOR 1");
        CHECK(kept[0].floor->movers.size() + 1 == shipped.movers.size());
        CHECK(load_blueprint(scenes[0].path) == shipped);
    }
}

TEST_CASE("the keys move through the rows, open one and close the panel") {
    const auto store = memory_store();
    keep_floor(store);
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        Screen screen(viewport, store);
        const auto tap = [&screen](Key key) {
            screen.input.tap(key);
            screen.frames();
        };
        screen.open("i4sim.screen.own");
        screen.input.move_to({2, 2});
        tap(Key::escape);
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(screen.session->request() == kinetra::SessionRequest::none);
        screen.open("i4sim.screen.own");
        screen.input.move_to({2, 2});
        tap(Key::down);
        tap(Key::enter);
        CHECK(screen.editing());
        screen.leave_editor();
        screen.open("i4sim.screen.own");
        screen.input.move_to({2, 2});
        tap(Key::enter);
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
    }
}

TEST_CASE("RENAME takes the keyboard: Enter keeps the name, Esc does not, a taken one says why") {
    const auto store = memory_store();
    keep_floor(store);
    keep_floor(store);
    Screen screen(desktop, store);
    const auto type = [&screen](std::string_view text) {
        for (int i = 0; i < 40; ++i) {
            screen.input.tap(Key::backspace);
            screen.frames(1);
        }
        screen.input.type(text);
        screen.frames(1);
    };
    const auto names = [&store] {
        std::vector<std::string> result;
        for (const auto &floor : kept_in(store))
            result.push_back(floor.name);
        std::ranges::sort(result);
        return result;
    };
    screen.open("i4sim.screen.own", 1);
    screen.click("i4sim.floor.rename");
    CHECK(shows(*screen.session, "i4sim.floor.name"));
    CHECK(unexplained(*screen.session) == 0);
    type("LINE A");
    screen.input.tap(Key::escape);
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.floor.panel"));
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.name"));
    CHECK(names() == std::vector<std::string>{"MY FLOOR 1", "MY FLOOR 2"});
    screen.click("i4sim.floor.rename");
    type("my floor 2");
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK_MESSAGE(shows(*screen.session, "i4sim.floor.name"), "the refused name stays to be changed");
    CHECK(names() == std::vector<std::string>{"MY FLOOR 1", "MY FLOOR 2"});
    type("LINE A");
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.name"));
    CHECK(names().front() == "LINE A");
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "LINE A | RUNNING");
}

TEST_CASE("RENAME works at the second try after another window changed the floor") {
    const auto store = memory_store();
    keep_floor(store);
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own", 1);
    screen.click("i4sim.floor.rename");
    FloorFiles other(store);
    auto theirs = other.list().floors.at(1);
    REQUIRE(theirs.name == "MY FLOOR 1");
    REQUIRE(other.save(theirs, starting_floor("ANY")));
    screen.input.type(" A");
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK_MESSAGE(shows(*screen.session, "i4sim.floor.name"), "the refused name stays to be tried again");
    CHECK(other.open(theirs.entry) == theirs.floor);
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.name"));
    CHECK(shows(*screen.session, "i4sim.floor.panel"));
    auto expected = *theirs.floor;
    expected.name = "MY FLOOR 1 A";
    CHECK(other.open(theirs.entry) == expected);
    CHECK(kept_in(store).size() == 2);
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "MY FLOOR 1 A | RUNNING");
}

TEST_CASE("RENAME of a floor that another window deleted takes it from the list") {
    const auto store = memory_store();
    keep_floor(store);
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own", 1);
    screen.click("i4sim.floor.rename");
    FloorFiles other(store);
    REQUIRE_FALSE(other.remove(other.list().floors.at(1)));
    screen.input.type(" A");
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
    CHECK(count_shown(*screen.session, "i4sim.screen.own") == 1);
    const auto left = kept_in(store);
    REQUIRE(left.size() == 1);
    CHECK(left[0].name == "MY FLOOR 2");
}

TEST_CASE("RENAME works at the second try after its first write landed unchecked") {
    const auto store = std::make_shared<FailingStore>();
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.rename");
    store->fault = FailingStore::Fault::unread;
    screen.input.type(" A");
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.floor.name"));
    store->fault = FailingStore::Fault::none;
    screen.input.tap(Key::enter);
    screen.frames();
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.name"));
    CHECK(shows(*screen.session, "i4sim.floor.panel"));
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].name == "MY FLOOR 1 A");
}

TEST_CASE("a finger cannot rename, because a phone opens no keyboard, and reads why") {
    const auto store = memory_store();
    keep_floor(store);
    for (const Vec2 viewport : {desktop, phone}) {
        Screen screen(viewport, store);
        screen.touch = true;
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.rename");
        CHECK(shows(*screen.session, "i4sim.floor.panel"));
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.name"));
    }
}

TEST_CASE("the editor says saved after the store confirmed it, and the reason when it did not") {
    const auto page = std::make_shared<kinetra_lab::testing::FakePageStorage::Keys>();
    const auto store = std::make_shared<kinetra_lab::WebStore>(
        std::make_unique<kinetra_lab::testing::FakePageStorage>(page, 40));
    Screen screen(desktop, store);
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    CHECK(page->empty());
    screen.leave_editor();
    REQUIRE(shows(*screen.session, "i4sim.screen.own"));
    screen.open("i4sim.screen.own");
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.rename"));
    screen.click("i4sim.floor.edit");
    CHECK(screen.editing());
    CHECK(shows(*screen.session, "i4sim.editor.problems"));
}

TEST_CASE("DELETE asks first, and a second press on its place keeps the floor") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        keep_floor(store);
        keep_floor(store);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        const auto place = rect_of(*screen.session, "i4sim.floor.delete");
        REQUIRE(place);
        for (const float down : {0.02f, 0.5f, 0.98f}) {
            const Vec2 point{place->center().x, place->top() + down * place->size.y};
            screen.press_at(point);
            CHECK(rect_of(*screen.session, "i4sim.floor.keep") == place);
            CHECK(shows(*screen.session, "i4sim.floor.delete_it"));
            for (const auto *row : {"i4sim.floor.run", "i4sim.floor.edit", "i4sim.floor.rename"})
                CHECK_FALSE(shows(*screen.session, row));
            CHECK(unexplained(*screen.session) == 0);
            CHECK(kept_in(store).size() == 2);
            screen.press_at(point);
            CHECK(kept_in(store).size() == 2);
            CHECK(rect_of(*screen.session, "i4sim.floor.delete") == place);
            CHECK(shows(*screen.session, "i4sim.floor.run"));
        }
    }
}

TEST_CASE("DELETE IT deletes that floor alone and goes back to the list") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        for (int i = 0; i < 3; ++i)
            keep_floor(store);
        REQUIRE(store->write("i4sim/floors/broken.json", "{ broken"));
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        auto left = kept_in(store);
        REQUIRE(left.size() == 4);
        left.erase(left.begin() + 1);
        screen.open("i4sim.screen.own", 1);
        screen.click("i4sim.floor.delete");
        screen.click("i4sim.floor.delete_it");
        CHECK(screen.session->status() == "Loadscreen");
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
        CHECK(unexplained(*screen.session) == 0);
        const auto kept = kept_in(store);
        REQUIRE(kept.size() == left.size());
        for (std::size_t i = 0; i < kept.size(); ++i) {
            CHECK(kept[i].entry == left[i].entry);
            CHECK(kept[i].text == left[i].text);
        }
    }
}

TEST_CASE("the keys ask before they delete: Enter twice and Esc keep the floor") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = memory_store();
        keep_floor(store);
        keep_floor(store);
        Screen screen(viewport, store);
        const auto tap = [&screen](Key key) {
            screen.input.tap(key);
            screen.frames();
        };
        screen.open("i4sim.screen.own");
        screen.input.move_to({2, 2});
        tap(Key::up);
        for (int press = 0; press < 6; ++press) {
            tap(Key::enter);
            CHECK(shows(*screen.session, press % 2 ? "i4sim.floor.delete" : "i4sim.floor.keep"));
        }
        CHECK(kept_in(store).size() == 2);
        tap(Key::enter);
        tap(Key::escape);
        CHECK(shows(*screen.session, "i4sim.floor.delete"));
        tap(Key::escape);
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(kept_in(store).size() == 2);
        screen.open("i4sim.screen.own");
        screen.input.move_to({2, 2});
        tap(Key::up);
        tap(Key::enter);
        tap(Key::up);
        tap(Key::enter);
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(kept_in(store).size() == 1);
    }
}

TEST_CASE("the close cross and a press beside the panel keep the floor while it asks") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = memory_store();
        keep_floor(store);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.delete");
        screen.click("i4sim.floor.close");
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        screen.open("i4sim.screen.own");
        CHECK(shows(*screen.session, "i4sim.floor.delete"));
        screen.click("i4sim.floor.delete");
        screen.press_at({3, 3});
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(kept_in(store).size() == 1);
    }
}

TEST_CASE("a floor that could not be deleted stays listed and can be tried again") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = std::make_shared<FailingStore>();
        keep_floor(store);
        keep_floor(store);
        const auto before = store->kept;
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        for (const auto fault : {FailingStore::Fault::throws, FailingStore::Fault::lost}) {
            store->fault = fault;
            screen.click("i4sim.floor.delete");
            screen.click("i4sim.floor.delete_it");
            CHECK(shows(*screen.session, "i4sim.floor.delete"));
            CHECK(store->kept == before);
        }
        store->fault = FailingStore::Fault::none;
        screen.click("i4sim.floor.close");
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.delete");
        screen.click("i4sim.floor.delete_it");
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 1);
        CHECK(store->kept.size() == 1);
    }
}

TEST_CASE("a floor that changed in another window is shown again before it can be deleted") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own");
    FloorFiles other(store);
    auto theirs = other.list().floors.at(0);
    REQUIRE(other.save(theirs, starting_floor("ANY")));
    screen.click("i4sim.floor.delete");
    screen.click("i4sim.floor.delete_it");
    CHECK(shows(*screen.session, "i4sim.floor.delete"));
    REQUIRE(kept_in(store).size() == 1);
    CHECK(kept_in(store)[0].text == theirs.text);
    screen.click("i4sim.floor.delete");
    screen.click("i4sim.floor.delete_it");
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
    CHECK(kept_in(store).empty());
}

TEST_CASE("a floor that was never saved can be deleted too") {
    const auto page = std::make_shared<kinetra_lab::testing::FakePageStorage::Keys>();
    const auto store = std::make_shared<kinetra_lab::WebStore>(
        std::make_unique<kinetra_lab::testing::FakePageStorage>(page, 40));
    Screen screen(desktop, store);
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    screen.leave_editor();
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.delete");
    CHECK(shows(*screen.session, "i4sim.floor.keep"));
    CHECK(unexplained(*screen.session) == 0);
    screen.click("i4sim.floor.delete_it");
    CHECK_FALSE(shows(*screen.session, "i4sim.screen.own"));
    CHECK(shows(*screen.session, "i4sim.screen.new_floor"));
}

TEST_CASE("a floor that cannot be opened stands on the start screen and does nothing") {
    const auto store = memory_store();
    REQUIRE(store->write("i4sim/floors/my-floor-1.json", "{ broken"));
    for (const Hand hand : hands) {
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        CHECK(count_shown(*screen.session, "i4sim.screen.broken") == 1);
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.screen.broken");
        screen.click("i4sim.screen.broken");
        CHECK(screen.session->status() == "Loadscreen");
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(store->read("i4sim/floors/my-floor-1.json") == "{ broken");
    }
}

TEST_CASE("the panel's rows stay in the window, apart and large enough for a finger") {
    for (const Vec2 viewport :
         {desktop, phone, Vec2{844, 390}, Vec2{568, 320}, Vec2{320, 568}, Vec2{2560, 1440}})
        for (const std::size_t rows : {std::size_t{2}, std::size_t{3}, std::size_t{4}, std::size_t{5}}) {
            CAPTURE(viewport.x);
            CAPTURE(viewport.y);
            CAPTURE(rows);
            const FloorPanelLayout layout(viewport, rows);
            CHECK(layout.panel.top() >= 0);
            CHECK(layout.panel.left() >= 0);
            CHECK(layout.panel.right() <= viewport.x);
            CHECK(layout.panel.bottom() <= viewport.y);
            CHECK(layout.close.right() <= layout.panel.right() + 0.01f);
            REQUIRE(layout.rows.size() == rows);
            for (std::size_t i = 0; i < rows; ++i) {
                CHECK(layout.rows[i].bottom() <= layout.panel.bottom());
                CHECK(layout.rows[i].size.y >= 40);
                CHECK(layout.rows[i].top() >= (i ? layout.rows[i - 1] : layout.picture).bottom());
            }
            if (rows < 3)
                continue;
            FloorPanelLayout asked = layout;
            asked.ask();
            REQUIRE(asked.rows.size() == 2);
            CHECK(asked.rows[0] == layout.rows[rows - 2]);
            CHECK(asked.rows[1] == layout.rows[rows - 1]);
            CHECK(asked.question.top() >= layout.picture.bottom());
            CHECK(asked.question.bottom() <= asked.rows[0].top());
            CHECK(asked.question.size.y >= 40);
            CHECK(asked.question.left() >= layout.panel.left());
            CHECK(asked.question.right() <= layout.panel.right());
        }
}

TEST_CASE("the launcher's ways in open the editor, the panel of one floor, or a run") {
    const auto store = memory_store();
    keep_floor(store);
    const auto start = [&](const FloorStart &how) {
        Screen screen(desktop, store);
        screen.session =
            create_floor_session(how, 42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR, 200, screen.memory);
        screen.frames();
        return std::pair{screen.session->status(), shows(*screen.session, "i4sim.floor.panel")};
    };
    CHECK(start({}) == std::pair{std::string("Editing | MY FLOOR 2"), false});
    CHECK(start({.entry = "i4sim/floors/my-floor-1.json"}) == std::pair{std::string("Loadscreen"), true});
    CHECK(start({.entry = "i4sim/floors/gone.json"}).first.starts_with("Loadscreen | This floor is gone"));
    CHECK(start({.run = starting_floor("MINE")}).first == "MINE | RUNNING");
}

TEST_CASE("a drag is saved when it ends, not for each cell that it passes") {
    const auto store = std::make_shared<FailingStore>();
    FloorDesk desk(store);
    std::optional<FloorEditor> editor;
    desk.open_new(editor);
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        editor->update(input.next_frame(), desktop, kinetra::GifButton::shown, 1.0 / 60);
        desk.follow(*editor);
    };
    const auto at = [&](int column, int row) {
        const FloorEditorLayout layout(desktop, kinetra::GifButton::shown);
        const Vec2 cell = editor->draft().recorded().cell_size;
        return editor->screen_point(layout, {(float(column) + 0.5f) * cell.x, (float(row) + 0.5f) * cell.y});
    };
    const auto tool = [&](FloorTool wanted) {
        for (const auto &control : editor->controls(desktop, kinetra::GifButton::shown))
            if (control.button == EditorButton::tool && control.index == std::size_t(wanted)) {
                input.move_to(control.rect.center()).click();
                break;
            }
        for (int i = 0; i < 3; ++i)
            frame();
    };
    tool(FloorTool::wall);
    REQUIRE(editor->draft().tool() == FloorTool::wall);
    const auto untouched = editor->draft().recorded();
    input.move_to(at(0, 0)).press_button(kinetra::MouseButton::left);
    frame();
    for (int row = 0; row < 4; ++row) {
        input.move_to(at(0, row));
        frame();
        CHECK(store->kept.empty());
    }
    CHECK(editor->draft().shown().zones.size() > untouched.zones.size());
    CHECK(editor->label().kept == FloorKept::untouched);
    input.release_button(kinetra::MouseButton::left);
    frame();
    frame();
    CHECK(editor->label().kept == FloorKept::saved);
    auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].floor->zones == editor->draft().recorded().zones);
    CHECK(kept[0].floor->zones.size() > untouched.zones.size());
    input.press(Key::control);
    input.tap(Key::z);
    frame();
    input.release(Key::control);
    frame();
    kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].floor->zones == untouched.zones);
}

TEST_CASE("two windows that edit one floor both keep their work") {
    const auto store = memory_store();
    keep_floor(store);
    Screen one(desktop, store), two(desktop, store);
    for (auto *screen : {&one, &two}) {
        screen->open("i4sim.screen.own");
        screen->click("i4sim.floor.edit");
        REQUIRE(screen->editing());
    }
    one.click("i4sim.editor.viper");
    one.click("i4sim.editor.delete");
    two.click("i4sim.editor.kuka");
    two.click("i4sim.editor.delete");
    CHECK(one.session->status() == "Editing | MY FLOOR 1");
    CHECK(two.session->status() == "Editing | MY FLOOR 2");
    one.click("i4sim.editor.undo");
    two.click("i4sim.editor.undo");
    two.click("i4sim.editor.redo");
    auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    std::ranges::sort(kept, {}, &FloorFile::name);
    const auto has = [](const FloorFile &file, Model model) {
        return std::ranges::count(file.floor->producers, model, &ProducerDefinition::model) == 1;
    };
    CHECK(has(kept[0], Model::viper));
    CHECK(has(kept[0], Model::kuka));
    CHECK(has(kept[1], Model::viper));
    CHECK_FALSE(has(kept[1], Model::kuka));
}

TEST_CASE("the editor goes on in the same floor after a save that landed unchecked") {
    const auto store = std::make_shared<FailingStore>();
    Screen screen(desktop, store);
    screen.open_editor();
    store->fault = FailingStore::Fault::unread;
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    CHECK(store->kept.size() == 1);
    store->fault = FailingStore::Fault::none;
    screen.click("i4sim.editor.undo");
    CHECK(screen.editing());
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].floor == starting_floor("MY FLOOR 1"));
}

TEST_CASE("the move to a new name is said, also when that save landed unchecked") {
    const auto store = std::make_shared<FailingStore>();
    keep_floor(store);
    FloorDesk desk(store);
    std::optional<FloorEditor> editor;
    desk.open_own(editor, desk.files().list().floors.at(0));
    FloorFiles other(store);
    auto theirs = other.list().floors.at(0);
    REQUIRE(other.save(theirs, starting_floor("ANY")));
    kinetra::SyntheticInput input;
    const FloorEditorLayout layout(desktop, kinetra::GifButton::shown);
    const Vec2 cell = editor->draft().recorded().cell_size;
    input.move_to(editor->screen_point(layout, {cell.x * 1.5f, cell.y / 2})).click();
    editor->update(input.next_frame(), desktop, kinetra::GifButton::shown, 1.0 / 60);
    input.tap(Key::del);
    editor->update(input.next_frame(), desktop, kinetra::GifButton::shown, 1.0 / 60);
    store->fault = FailingStore::Fault::unread;
    desk.follow(*editor);
    CHECK(desk.file().state == FloorState::unsaved);
    CHECK(editor->label().name == "MY FLOOR 2");
    CHECK(editor->draft().message() == "MY FLOOR 1 changed in another window: yours goes on as MY FLOOR 2");
    CHECK(store->kept.size() == 2);
}

TEST_CASE("a run from the editor goes back to the same file") {
    const auto store = memory_store();
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.edit");
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    screen.click("i4sim.editor.run");
    REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
    screen.frames(20);
    screen.input.tap(Key::control);
    screen.frames();
    screen.click("i4sim.editor.back");
    screen.click("i4sim.editor.kuka");
    screen.click("i4sim.editor.delete");
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].name == "MY FLOOR 1");
    CHECK(kept[0].floor->producers.size() + 2 == starting_floor("ANY").producers.size());
}

TEST_CASE("a name that is typed stops at thirty characters, also with accents") {
    for (const std::string_view letter : {"A", "É"}) {
        CAPTURE(letter);
        const auto store = memory_store();
        keep_floor(store);
        Screen screen(desktop, store);
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.rename");
        for (int i = 0; i < 12; ++i) {
            screen.input.tap(Key::backspace);
            screen.frames(1);
        }
        std::string expected;
        for (std::size_t i = 0; i < longest_floor_name + 5; ++i) {
            screen.input.type(letter);
            screen.frames(1);
            if (i < longest_floor_name)
                expected += letter;
        }
        screen.input.tap(Key::enter);
        screen.frames();
        CHECK(kept_in(store).at(0).name == expected);
    }
}

TEST_CASE("a click in the name of a floor puts the next letter where it points") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = memory_store();
        keep_floor(store);
        Screen screen(viewport, store);
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.rename");
        const auto field = rect_of(*screen.session, "i4sim.floor.name");
        REQUIRE(field.has_value());
        screen.press_at({field->left() + 1, field->center().y});
        screen.input.type("A");
        screen.frames(1);
        screen.press_at({field->right() - 1, field->center().y});
        screen.input.type("B");
        screen.frames(1);
        screen.input.tap(Key::enter);
        screen.frames();
        CHECK(kept_in(store).at(0).name == "AMY FLOOR 1B");
    }
}

TEST_CASE("leaving an unsaved floor chooses its own card, not another unsaved one") {
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::full;
    Screen screen(desktop, store);
    const auto edit = [&screen] {
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        screen.leave_editor();
        screen.input.move_to({2, 2});
        screen.frames();
    };
    for (int floor = 0; floor < 2; ++floor) {
        screen.open("i4sim.screen.new_floor");
        edit();
    }
    for (std::size_t card = 0; card < 2; ++card) {
        CAPTURE(card);
        screen.open("i4sim.screen.own", card);
        screen.click("i4sim.floor.edit");
        const auto name = screen.session->status().substr(std::string_view("Editing | ").size());
        screen.leave_editor();
        screen.input.move_to({2, 2});
        screen.frames();
        screen.input.tap(Key::enter);
        screen.frames();
        REQUIRE(shows(*screen.session, "i4sim.floor.panel"));
        screen.click("i4sim.floor.run");
        CHECK(screen.session->status() == name + " | RUNNING");
        screen.input.tap(Key::control);
        screen.frames();
        screen.click("i4sim.settings.blueprints");
        screen.input.move_to({2, 2});
        screen.frames();
    }
}

TEST_CASE("an unsaved floor stays through a run from the editor and one from its card") {
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::full;
    Screen screen(desktop, store);
    const auto settings = [&screen](std::string_view card) {
        screen.input.tap(Key::control);
        screen.frames();
        screen.click(card);
    };
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    screen.click("i4sim.editor.run");
    REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
    settings("i4sim.editor.back");
    screen.leave_editor();
    CHECK(count_shown(*screen.session, "i4sim.screen.own") == 1);
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.run");
    settings("i4sim.settings.blueprints");
    screen.open("i4sim.screen.new_floor");
    REQUIRE(screen.session->status() == "Editing | MY FLOOR 2");
    screen.leave_editor();
    REQUIRE(count_shown(*screen.session, "i4sim.screen.own") == 1);
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.edit");
    REQUIRE(screen.editing());
    CHECK_MESSAGE(shows(*screen.session, "i4sim.editor.problems"), "the Viper is still gone");
}

TEST_CASE("every new floor and copy stays while your floors cannot be listed") {
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::unlisted;
    Screen screen(desktop, store);
    const auto change = [&screen] {
        screen.click("i4sim.editor.mover");
        screen.click("i4sim.editor.delete");
        screen.leave_editor();
    };
    screen.open("i4sim.screen.scene");
    screen.click("i4sim.floor.copy");
    change();
    REQUIRE_FALSE(shows(*screen.session, "i4sim.screen.new_floor"));
    screen.press_at(kinetra::MenuLayout(desktop, 2 * kinetra::MenuLayout::page_size).previous_page.center());
    screen.open("i4sim.screen.new_floor");
    CHECK(screen.session->status() == "Editing | MY FLOOR 2");
    change();
    CHECK(store->kept.empty());
    store->fault = FailingStore::Fault::none;
    screen.session.reset();
    CHECK(kept_in(store).size() == 2);
}

TEST_CASE("a floor that found no room is tried once more when i4sim closes, wherever you are") {
    for (const std::string_view place : {"list", "editor", "run"}) {
        CAPTURE(place);
        const auto store = std::make_shared<FailingStore>();
        store->fault = FailingStore::Fault::full;
        Screen screen(desktop, store);
        screen.open_editor();
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        if (place == "list")
            screen.leave_editor();
        else if (place == "run")
            screen.click("i4sim.editor.run");
        REQUIRE(store->kept.empty());
        store->fault = FailingStore::Fault::none;
        screen.session.reset();
        const auto kept = kept_in(store);
        REQUIRE(kept.size() == 1);
        CHECK(kept[0].floor->producers.size() + 1 == starting_floor("ANY").producers.size());
    }
}

TEST_CASE("leaving a floor that another window changed chooses your version, not theirs") {
    for (const bool room : {false, true}) {
        CAPTURE(room);
        const auto store = std::make_shared<FailingStore>();
        keep_floor(store);
        Screen screen(desktop, store);
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.edit");
        FloorFiles other(store);
        auto theirs = other.list().floors.at(0);
        REQUIRE(other.save(theirs, starting_floor("ANY")));
        if (!room)
            store->fault = FailingStore::Fault::full;
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        screen.leave_editor();
        CHECK(count_shown(*screen.session, "i4sim.screen.own") == 2);
        screen.input.move_to({2, 2});
        screen.frames();
        screen.input.tap(Key::enter);
        screen.frames();
        REQUIRE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(shows(*screen.session, "i4sim.floor.rename") == room);
        screen.click("i4sim.floor.edit");
        CHECK_MESSAGE(shows(*screen.session, "i4sim.editor.problems"), "the Viper is gone in yours alone");
    }
}

TEST_CASE("a floor that finds room while you leave it is still the lit card") {
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::full;
    Screen screen(desktop, store);
    for (int floor = 0; floor < 2; ++floor) {
        screen.open("i4sim.screen.new_floor");
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        screen.leave_editor();
    }
    screen.open("i4sim.screen.own", 1);
    screen.click("i4sim.floor.edit");
    REQUIRE(screen.editing());
    store->fault = FailingStore::Fault::none;
    screen.leave_editor();
    CHECK(kept_in(store).size() == 2);
    screen.input.move_to({2, 2});
    screen.frames();
    screen.input.tap(Key::enter);
    screen.frames();
    REQUIRE(shows(*screen.session, "i4sim.floor.panel"));
    CHECK(shows(*screen.session, "i4sim.floor.rename"));
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}
