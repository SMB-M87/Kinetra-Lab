#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/floor_screen.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/random.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace i4sim;
using i4sim::testing::desktop;
using i4sim::testing::phone;
using i4sim::testing::Screen;
using kinetra::GifButton;
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::SyntheticInput;
using kinetra::ui::Rect;
using kinetra_lab::testing::count_shown;
using kinetra_lab::testing::overlap;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::unexplained;

namespace {

Vec2 cell(int column, int row) {
    return {float(column) * 240 + 120, float(row) * 240 + 120};
}

Blueprint walled_in() {
    FloorDraft draft(starting_floor("MY FLOOR 1"));
    draft.resize({60, 40});
    draft.choose(FloorTool::wall);
    draft.press(cell(0, 0));
    for (const Vec2 at : {cell(0, 2), cell(2, 2), cell(2, 0)})
        draft.drag(at);
    draft.release();
    return draft.recorded();
}

std::shared_ptr<const Simulation> run_for(int ticks) {
    Simulation run(starting_floor("MY FLOOR 1"), 42);
    run.run();
    for (int i = 0; i < ticks; ++i)
        run.tick();
    return std::make_shared<const Simulation>(std::move(run));
}

struct Desk {
    Vec2 viewport;
    bool touch{};
    FloorEditor editor{starting_floor("MY FLOOR 1")};
    SyntheticInput input{};
    bool ran{}, went_on{};
    float density{1};

    void frame(int count = 1) {
        for (int i = 0; i < count; ++i) {
            auto next = input.next_frame();
            next.density = density;
            const auto event = editor.update(next, viewport, GifButton::shown, 1.0 / 60);
            ran = event.run || ran;
            went_on = event.go_on || went_on;
        }
    }
    FloorEditorLayout layout() const { return {viewport, GifButton::shown}; }
    Vec2 at(Vec2 place) const { return editor.screen_point(layout(), place); }
    void tap(Vec2 point) {
        if (touch)
            input.touch_tap(1, point);
        else
            input.move_to(point).click();
        frame(3);
    }
    void drag(std::vector<Vec2> places) {
        const Vec2 first = at(places.front());
        if (touch)
            input.touch_down(1, first);
        else
            input.move_to(first).press_button(MouseButton::left);
        frame();
        for (const Vec2 place : places) {
            if (touch)
                input.touch_move(1, at(place));
            else
                input.move_to(at(place));
            frame();
        }
        if (touch)
            input.touch_up(1);
        else
            input.release_button(MouseButton::left);
        frame(2);
    }
    std::optional<EditorControl> control(EditorButton button, std::size_t index = 0) const {
        for (const auto &each : editor.controls(viewport, GifButton::shown))
            if (each.button == button && each.index == index)
                return each;
        return std::nullopt;
    }
    void push(EditorButton button, std::size_t index = 0) {
        const auto found = control(button, index);
        CAPTURE(int(button));
        REQUIRE(found.has_value());
        tap(found->rect.center());
    }
    void choose(FloorTool tool) { push(EditorButton::tool, std::size_t(tool)); }
    const Blueprint &floor() const { return editor.draft().recorded(); }
};

const std::array desks{Desk{desktop, false}, Desk{desktop, true}, Desk{phone, false}, Desk{phone, true}};

void check_controls(const FloorEditor &editor, Vec2 viewport) {
    CAPTURE(viewport.x);
    CAPTURE(viewport.y);
    for (const auto gif : {GifButton::shown, GifButton::hidden}) {
        const auto layout = editor.layout(viewport, gif);
        std::vector<Rect> places{layout.edit, layout.name, layout.floor};
        if (layout.run_line)
            places.push_back(*layout.run_line);
        if (layout.wide)
            places.push_back(layout.status);
        const auto controls = editor.controls(viewport, gif);
        for (const auto &control : controls)
            places.push_back(control.rect);
        for (std::size_t i = 0; i < places.size(); ++i) {
            CAPTURE(i);
            CHECK(places[i].size.x > 0);
            CHECK(places[i].size.y > 0);
            CHECK(places[i].left() >= 0);
            CHECK(places[i].top() >= (i == 0 ? 0 : kinetra::SettingsOverlay::toolbar_height));
            CHECK(places[i].right() <= viewport.x + 0.01f);
            CHECK(places[i].bottom() <= viewport.y + 0.01f);
            for (std::size_t j = 0; j < i; ++j)
                CHECK_MESSAGE(!overlap(places[i], places[j]), i << " lies over " << j);
        }
        if (const auto list = editor.problems(layout)) {
            CHECK(list->panel.bottom() <= layout.side.bottom() + 0.01f);
            CHECK(list->rows.size() + list->hidden == editor.draft().problems().size());
            for (const auto &row : list->rows)
                CHECK(row.rect.bottom() <= list->panel.bottom());
        }
        if (const auto card = editor.card(layout))
            CHECK(card->panel.bottom() <= layout.side.bottom() + 0.01f);
    }
}
}

TEST_CASE("the controls stay in the window and apart at every size") {
    for (const Vec2 viewport : {desktop, phone, Vec2{1920, 1080}, Vec2{844, 390}, Vec2{1024, 768},
                                Vec2{768, 1024}, Vec2{360, 640}, Vec2{320, 568}, Vec2{412, 915}}) {
        Desk desk{viewport};
        check_controls(desk.editor, viewport);
        if (!desk.layout().wide) {
            desk.push(EditorButton::size);
            check_controls(desk.editor, viewport);
        }
        desk.tap(desk.at(cell(1, 0)));
        REQUIRE(desk.editor.draft().selected().has_value());
        check_controls(desk.editor, viewport);
        for (int i = 0; i < 4; ++i) {
            desk.tap(desk.at(std::array{cell(1, 0), cell(5, 0), cell(1, 4), cell(5, 4)}[std::size_t(i)]));
            desk.push(EditorButton::remove);
            check_controls(desk.editor, viewport);
        }
        for (int i = 0; i < 3; ++i) {
            desk.tap(desk.at(cell(2 + i, 2)));
            check_controls(desk.editor, viewport);
            desk.push(EditorButton::remove);
        }
        CHECK(desk.editor.draft().problems().size() == 5);
        check_controls(desk.editor, viewport);
    }
}

TEST_CASE("the line about the stopped run makes room beside every name, and leaves the rest in place") {
    for (const Vec2 viewport : {desktop, phone, Vec2{1920, 1080}, Vec2{844, 390}, Vec2{1024, 768},
                                Vec2{768, 1024}, Vec2{360, 640}, Vec2{320, 568}, Vec2{412, 915}})
        for (const auto &name : {std::string("MY FLOOR 1"), std::string(30, 'W')}) {
            FloorEditor editor(starting_floor(name));
            editor.label({name, "saved until you close the program", FloorKept::lost});
            const auto before = editor.layout(viewport, GifButton::shown);
            CHECK_FALSE(before.run_line.has_value());
            CHECK(editor.stopped_text().empty());
            CHECK(editor.run_label() == "RUN");
            editor.run_stopped(42.7);
            CHECK(editor.stopped_text() == "The run stopped at 0:42.");
            CHECK(editor.run_label() == "RUN FROM 0:00");
            check_controls(editor, viewport);
            const auto after = editor.layout(viewport, GifButton::shown);
            REQUIRE(after.run_line.has_value());
            CHECK(after.floor.bottom() == doctest::Approx(before.floor.bottom()));
            CHECK(after.side.top() == doctest::Approx(before.side.top()));
            CHECK(after.run.top() == doctest::Approx(before.run.top()));
            if (after.wide)
                CHECK(after.floor.size.y == doctest::Approx(before.floor.size.y));
        }
}

TEST_CASE("the line about the stopped run reads its time as a clock, and RUN warns about problems first") {
    FloorEditor editor(starting_floor("MY FLOOR 1"));
    for (const auto &[seconds, clock] : {std::pair{0.4, "0:00"}, std::pair{59.99, "0:59"},
                                         std::pair{725.0, "12:05"}, std::pair{3725.0, "1:02:05"}}) {
        editor.run_stopped(seconds);
        CHECK(editor.stopped_text() == "The run stopped at " + std::string(clock) + ".");
    }
    editor.run_stopped(std::nullopt);
    CHECK(editor.stopped_text().empty());
    editor.run_stopped(42);
    auto floor = starting_floor("MY FLOOR 1");
    floor.producers.pop_back();
    FloorEditor broken(floor);
    broken.run_stopped(42);
    REQUIRE_FALSE(broken.draft().problems().empty());
    CHECK(broken.run_label() == "RUN ANYWAY");
}

TEST_CASE("a paused run puts CONTINUE in RUN's place with FROM 0:00 beside it, at every size") {
    const auto run = run_for(2000);
    for (const Vec2 viewport : {desktop, phone, Vec2{1920, 1080}, Vec2{844, 390}, Vec2{1024, 768},
                                Vec2{768, 1024}, Vec2{360, 640}, Vec2{320, 568}, Vec2{412, 915}})
        for (const auto &name : {std::string("MY FLOOR 1"), std::string(30, 'W')}) {
            CAPTURE(viewport.x);
            FloorEditor editor(starting_floor(name));
            editor.label({name, "saved until you close the program", FloorKept::lost});
            const auto before = editor.layout(viewport, GifButton::shown);
            editor.hold_run(run);
            check_controls(editor, viewport);
            const auto after = editor.layout(viewport, GifButton::shown);
            REQUIRE((after.run_line && after.from_start));
            CHECK(after.run.right() == doctest::Approx(before.run.right()));
            CHECK(after.run.top() == doctest::Approx(before.run.top()));
            CHECK(after.floor.bottom() == doctest::Approx(before.floor.bottom()));
            const auto controls = editor.controls(viewport, GifButton::shown);
            const auto button = [&](EditorButton wanted) {
                const auto found = std::ranges::find(controls, wanted, &EditorControl::button);
                REQUIRE(found != controls.end());
                return *found;
            };
            CHECK(button(EditorButton::go_on).card == "i4sim.editor.continue");
            CHECK(button(EditorButton::go_on).rect.left() == after.run.left());
            CHECK(button(EditorButton::run).card == "i4sim.editor.from_start");
            CHECK(button(EditorButton::run).rect.left() == after.from_start->left());
            if (viewport == phone) {
                const std::array row{after.undo, after.redo, *after.from_start, after.run};
                const std::array wide{66.f, 66.f, 98.f, 126.f};
                for (std::size_t i = 0; i < row.size(); ++i) {
                    CHECK(row[i].size.x == doctest::Approx(wide[i]));
                    CHECK(row[i].size.y == doctest::Approx(48));
                }
            }
            editor.let_run_go();
            const auto gone = editor.layout(viewport, GifButton::shown);
            CHECK_FALSE((gone.run_line || gone.from_start));
            CHECK(gone.run.left() == doctest::Approx(before.run.left()));
        }
}

TEST_CASE("the words of a paused run give its time and the orders that movers carry") {
    const auto run = run_for(2000);
    const auto carried = std::ranges::count_if(run->fleet().movers,
                                               [](const auto &mover) { return mover.product.has_value(); });
    REQUIRE(carried > 1);
    FloorEditor editor(starting_floor("MY FLOOR 1"));
    editor.run_stopped(3);
    editor.hold_run(run);
    CHECK(editor.stopped_text().empty());
    CHECK(editor.paused_text() == "Paused at 0:10.");
    CHECK(editor.run_label() == "CONTINUE");
    CHECK(editor.status() ==
          "EDITING, PAUSED AT 0:10 4 STATIONS 3 MOVERS " + std::to_string(carried) + " ORDERS UNDER WAY");
    CHECK(editor.counts() == "4 stations, 3 movers");
    editor.run_stopped(3);
    CHECK(editor.paused_text().empty());
    CHECK(editor.run_label() == "RUN FROM 0:00");
}

TEST_CASE("a paused run's mover is taken where it stands now, and CONTINUE and FROM 0:00 are two events") {
    const auto run = run_for(2000);
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        desk.editor.hold_run(run);
        const auto view = desk.editor.layout(desk.viewport, GifButton::shown);
        for (std::size_t i = 0; i < run->fleet().movers.size(); ++i) {
            CAPTURE(i);
            desk.tap(desk.editor.screen_point(view, run->fleet().movers[i].body.position));
            REQUIRE(desk.editor.draft().selected().has_value());
            CHECK(*desk.editor.draft().selected() == Piece{PieceKind::mover, i});
        }
        desk.push(EditorButton::go_on);
        CHECK(desk.went_on);
        CHECK_FALSE(desk.ran);
        desk.went_on = false;
        desk.push(EditorButton::run);
        CHECK(desk.ran);
        CHECK_FALSE(desk.went_on);
        CHECK_FALSE(desk.editor.draft().can_undo());
    }
}

TEST_CASE("the forecast is asked once for a selection and once for a change, never every frame") {
    const auto run = run_for(2000);
    Desk desk{desktop};
    desk.frame(5);
    desk.tap(desk.at(desk.floor().producers.at(0).position));
    CHECK(desk.editor.notes_asked() == 0);
    desk.editor.hold_run(run);
    CHECK(desk.editor.notes_asked() == 1);
    desk.frame(60);
    CHECK(desk.editor.notes_asked() == 1);
    const auto place = [&](Vec2 at) {
        return desk.editor.screen_point(desk.editor.layout(desktop, GifButton::shown), at);
    };
    desk.tap(place(desk.floor().producers.at(1).position));
    REQUIRE(desk.editor.draft().selected() == Piece{PieceKind::station, 1});
    desk.frame(60);
    CHECK(desk.editor.notes_asked() == 2);
    desk.push(EditorButton::wider);
    desk.frame(60);
    CHECK(desk.editor.notes_asked() == 3);
    desk.push(EditorButton::close);
    desk.frame(60);
    CHECK(desk.editor.notes_asked() == 3);
    CHECK_FALSE(desk.editor.note().has_value());
    desk.editor.let_run_go();
    desk.frame(60);
    CHECK(desk.editor.notes_asked() == 3);
}

TEST_CASE("the card of a busy piece keeps up with deletions and UNDO, and goes with the run") {
    const auto run = run_for(2000);
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        desk.editor.hold_run(run);
        const auto view = desk.editor.layout(desk.viewport, GifButton::shown);
        const auto &movers = run->fleet().movers;
        const auto carrier =
            std::ranges::find_if(movers, [](const auto &mover) { return mover.product.has_value(); });
        REQUIRE(carrier != movers.end());
        desk.tap(desk.editor.screen_point(view, carrier->body.position));
        REQUIRE(desk.editor.note().has_value());
        CHECK(desk.editor.note()->title == "Carries an order.");
        const auto card = desk.editor.card(view).value();
        REQUIRE(card.note.has_value());
        CHECK(card.note->title == std::vector<std::string>{"Carries an order."});
        desk.push(EditorButton::remove);
        CHECK_FALSE(desk.editor.note().has_value());
        CHECK(desk.floor().movers.size() == movers.size() - 1);
        desk.push(EditorButton::undo);
        desk.tap(desk.editor.screen_point(view, carrier->body.position));
        REQUIRE(desk.editor.note().has_value());
        CHECK(desk.editor.note()->title == "Carries an order.");
        desk.editor.let_run_go();
        CHECK_FALSE(desk.editor.note().has_value());
    }
}

TEST_CASE("whatever the card says fits in it, with its buttons in reach, at every size") {
    constexpr std::array answers{OrderNext::goes_to_station,     OrderNext::waits_for_station,
                                 OrderNext::no_station,          OrderNext::waits_for_repair,
                                 OrderNext::no_station_in_reach, OrderNext::makes_way_first,
                                 OrderNext::next_free_mover,     OrderNext::no_mover};
    std::vector<PieceNote> notes;
    const auto add = [&](PieceKind kind, const std::vector<OrderForecast> &orders) {
        notes.push_back(note_about({kind, orders}));
        notes.push_back(note_about({kind, orders, true, true}));
    };
    const auto long_name = [](char last) { return std::string(99, 'W') + last; };
    add(PieceKind::station, {});
    for (const auto first : answers) {
        add(PieceKind::mover, {{1, first, long_name('1')}});
        add(PieceKind::station, std::vector<OrderForecast>(12, {1, first, long_name('1')}));
        for (const auto second : answers)
            add(PieceKind::station, {{1, first, long_name('1')},
                                     {2, second, long_name('2')},
                                     {3, OrderNext::goes_to_station, long_name('3')}});
    }
    FloorEditor editor(starting_floor(std::string(30, 'W')));
    editor.hold_run(run_for(200));
    FloorDraft chosen(starting_floor("MY FLOOR 1"));
    chosen.select(Piece{PieceKind::station, 0});
    for (const Vec2 viewport :
         {desktop, phone, Vec2{844, 390}, Vec2{320, 568}, Vec2{320, 480}, Vec2{390, 600}, Vec2{900, 600},
          Vec2{1920, 1080}, Vec2{768, 1024}, Vec2{412, 915}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const auto layout = editor.layout(viewport, GifButton::shown);
        const float unit = layout.unit, body = editor_style::body * unit;
        for (const auto &note : notes) {
            CAPTURE(note.detail);
            const auto card = piece_card(layout, chosen, note).value();
            REQUIRE(card.note.has_value());
            const Rect box = card.note->rect;
            const auto lines = card.note->title.size() + card.note->detail.size();
            float widest = 0;
            for (const auto *words : {&card.note->title, &card.note->detail})
                for (const auto &line : *words)
                    widest = std::max(widest, kinetra::text_width(line) * body);
            const bool fits = card.panel.bottom() <= layout.side.bottom() + 0.01f &&
                              float(lines) * editor_style::line * unit <= box.size.y + 0.01f &&
                              widest <= box.size.x - 20 * unit + 0.5f && box.top() > card.close.bottom() &&
                              card.panel.contains(box.corner) && box.right() < card.panel.right();
            CHECK(fits);
            for (const Rect button : {card.turn, card.copy, card.remove})
                if (button.top() < box.bottom() || button.bottom() > card.panel.bottom())
                    FAIL_CHECK("a button lies outside its place");
        }
    }
}

TEST_CASE("the problem list stays in its place below a card with a long note") {
    const auto long_name = [](char last) { return std::string(99, 'W') + last; };
    const auto note = note_about({PieceKind::station,
                                  {{1, OrderNext::goes_to_station, long_name('1')},
                                   {2, OrderNext::goes_to_station, long_name('2')},
                                   {3, OrderNext::waits_for_repair, ""}},
                                  true,
                                  true});
    Blueprint floor = walled_in();
    std::erase_if(floor.producers, [](const auto &producer) { return producer.model != Model::kuka; });
    FloorDraft draft(floor);
    draft.select(Piece{PieceKind::station, 0});
    REQUIRE(draft.problems().size() == 4);
    const FloorEditor editor(floor);
    for (const Vec2 viewport : {desktop, Vec2{844, 390}, Vec2{900, 600}, Vec2{1920, 1080}, Vec2{1024, 768}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const auto layout = editor.layout(viewport, GifButton::shown);
        REQUIRE(layout.wide);
        const auto card = piece_card(layout, draft, note);
        const auto list = problem_list(layout, draft, card);
        if (!list)
            continue;
        CHECK_FALSE(overlap(card->panel, list->panel));
        CHECK(list->panel.bottom() <= layout.side.bottom() + 0.01f);
        CHECK(list->rows.size() + list->hidden == draft.problems().size());
        for (const auto &row : list->rows)
            CHECK(row.rect.bottom() <= list->panel.bottom());
    }
}

TEST_CASE("mouse and touch place, move, draw and undo at both sizes") {
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        const auto first = desk.floor();
        desk.choose(FloorTool::viper);
        desk.tap(desk.at(cell(6, 2)));
        CHECK(desk.floor().producers.size() == 5);
        const auto placed = desk.floor();
        desk.drag({cell(6, 2), cell(5, 2), cell(5, 1), cell(6, 1), cell(6, 3)});
        CHECK(desk.floor().producers.back().position == cell(6, 3));
        const auto moved = desk.floor();
        desk.choose(FloorTool::wall);
        desk.drag({cell(0, 0), cell(0, 4)});
        CHECK(desk.floor().zones.size() == 5);
        const auto walled = desk.floor();
        desk.push(EditorButton::undo);
        CHECK(desk.floor() == moved);
        desk.push(EditorButton::undo);
        CHECK(desk.floor() == placed);
        desk.push(EditorButton::undo);
        CHECK(desk.floor() == first);
        desk.push(EditorButton::undo);
        CHECK(desk.floor() == first);
        for (int i = 0; i < 3; ++i)
            desk.push(EditorButton::redo);
        CHECK(desk.floor() == walled);
        CHECK_FALSE(desk.ran);
        desk.push(EditorButton::run);
        CHECK(desk.ran);
    }
}

TEST_CASE("every button of a selected piece works with mouse and touch at both sizes") {
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        desk.tap(desk.at(cell(1, 0)));
        const auto stop = desk.floor().producers.front().processing_position;
        desk.push(EditorButton::turn);
        CHECK(desk.floor().producers.front().processing_position != stop);
        desk.push(EditorButton::copy);
        CHECK(desk.floor().producers.size() == 5);
        desk.push(EditorButton::remove);
        CHECK(desk.floor().producers.size() == 4);
        CHECK_FALSE(desk.control(EditorButton::close).has_value());
        desk.tap(desk.at(cell(2, 2)));
        CHECK_FALSE(desk.control(EditorButton::turn)->enabled);
        desk.push(EditorButton::turn);
        CHECK(desk.editor.draft().message() == refusal_message(EditRefusal::not_a_station));
        desk.push(EditorButton::close);
        CHECK_FALSE(desk.editor.draft().selected().has_value());
    }
}

TEST_CASE("the size buttons add and take columns and rows") {
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        if (!desk.layout().wide) {
            CHECK_FALSE(desk.control(EditorButton::wider).has_value());
            desk.push(EditorButton::size);
        }
        desk.push(EditorButton::wider);
        desk.push(EditorButton::deeper);
        CHECK(floor_size(desk.floor()) == FloorSize{8, 6});
        desk.push(EditorButton::narrower);
        desk.push(EditorButton::shallower);
        CHECK(desk.floor() == starting_floor("MY FLOOR 1"));
        const Vec2 corner = desk.at(desk.floor().dimension);
        CHECK(desk.layout().floor.contains(corner));
        CHECK(desk.layout().floor.contains(desk.at({0, 0})));
    }
}

TEST_CASE("two fingers zoom and pan the floor and never edit it") {
    Desk desk{phone, true};
    desk.choose(FloorTool::wall);
    const auto before = desk.floor();
    const Vec2 middle = desk.layout().floor.center();
    const float whole = desk.editor.camera(desk.layout()).pixels_per_unit;
    desk.input.touch_down(1, middle - Vec2{30, 0});
    desk.frame();
    desk.input.touch_move(1, middle - Vec2{90, 0});
    desk.frame();
    CHECK(desk.editor.draft().dragging());
    desk.input.touch_down(2, middle + Vec2{30, 0});
    desk.frame();
    CHECK_FALSE(desk.editor.draft().dragging());
    desk.input.touch_move(2, middle + Vec2{150, 0});
    desk.frame();
    const auto zoomed = desk.editor.camera(desk.layout());
    CHECK(zoomed.pixels_per_unit == doctest::Approx(2 * whole));
    desk.input.touch_move(1, middle + Vec2{-110, 0}).touch_move(2, middle + Vec2{130, 0});
    desk.frame();
    CHECK(desk.editor.camera(desk.layout()).position.x > zoomed.position.x);
    desk.input.touch_up(2);
    desk.frame();
    desk.input.touch_move(1, middle + Vec2{60, 60});
    desk.frame();
    desk.input.touch_up(1);
    desk.frame(2);
    CHECK(desk.floor() == before);
    CHECK_FALSE(desk.editor.draft().can_undo());
    desk.drag({cell(3, 1), cell(3, 0)});
    CHECK_MESSAGE(desk.floor().zones.size() == 2, "a finger hits the cell it points at after a zoom");
}

TEST_CASE("the wheel zooms at the pointer, a right drag pans and F shows the whole floor") {
    Desk desk{desktop};
    const auto whole = desk.editor.camera(desk.layout());
    const Vec2 pointer = desk.at(cell(5, 1));
    desk.input.move_to(pointer).scroll(3);
    desk.frame();
    const auto zoomed = desk.editor.camera(desk.layout());
    CHECK(zoomed.pixels_per_unit > whole.pixels_per_unit);
    CHECK(kinetra::distance(desk.at(cell(5, 1)), pointer) < 0.5f);
    desk.input.press_button(MouseButton::right);
    desk.frame();
    desk.input.move_to(pointer - Vec2{50, 20});
    desk.frame();
    CHECK(kinetra::distance(desk.at(cell(5, 1)), pointer - Vec2{50, 20}) < 0.5f);
    desk.input.release_button(MouseButton::right).tap(Key::f);
    desk.frame();
    CHECK(desk.editor.camera(desk.layout()).pixels_per_unit == whole.pixels_per_unit);
    desk.input.scroll(-20);
    desk.frame();
    CHECK(desk.editor.camera(desk.layout()).pixels_per_unit == whole.pixels_per_unit);
    CHECK_FALSE(desk.editor.draft().can_undo());
}

TEST_CASE("the keys undo, redo, delete and let go") {
    Desk desk{desktop};
    const auto first = desk.floor();
    desk.tap(desk.at(cell(1, 0)));
    desk.input.tap(Key::del);
    desk.frame();
    const auto without = desk.floor();
    CHECK(without.producers.size() == 3);
    desk.input.press(Key::control).tap(Key::z);
    desk.frame();
    CHECK(desk.floor() == first);
    desk.input.tap(Key::y);
    desk.frame();
    CHECK(desk.floor() == without);
    desk.input.tap(Key::z);
    desk.frame();
    CHECK(desk.floor() == first);
    desk.input.press(Key::shift).tap(Key::z);
    desk.frame();
    CHECK_MESSAGE(desk.floor() == without, "Ctrl+Shift+Z is redo, not undo");
    desk.input.release(Key::shift).release(Key::control).tap(Key::z);
    desk.frame();
    CHECK_MESSAGE(desk.floor() == without, "Z alone does nothing");
    desk.choose(FloorTool::kuka);
    desk.tap(desk.at(cell(5, 0)));
    desk.input.tap(Key::escape);
    desk.frame();
    CHECK_FALSE(desk.editor.draft().selected().has_value());
    CHECK(desk.editor.draft().tool() == FloorTool::kuka);
    desk.input.tap(Key::escape);
    desk.frame();
    CHECK_FALSE(desk.editor.draft().tool().has_value());
    desk.input.move_to(desk.at(cell(5, 0))).press_button(MouseButton::left);
    desk.frame();
    desk.input.move_to(desk.at(cell(4, 0)));
    desk.frame();
    CHECK(desk.editor.draft().dragging());
    desk.input.tap(Key::escape);
    desk.frame();
    desk.input.release_button(MouseButton::left);
    desk.frame();
    CHECK(desk.floor() == without);
}

TEST_CASE("a lost focus drops the drag") {
    Desk desk{desktop};
    const auto before = desk.floor();
    desk.input.move_to(desk.at(cell(1, 0))).press_button(MouseButton::left);
    desk.frame();
    desk.input.move_to(desk.at(cell(2, 0)));
    desk.frame();
    CHECK(desk.editor.draft().dragging());
    desk.input.lose_focus();
    desk.frame(2);
    CHECK_FALSE(desk.editor.draft().dragging());
    CHECK(desk.floor() == before);
}

TEST_CASE("the list of problems shows the place of one") {
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        desk.editor = FloorEditor(walled_in());
        REQUIRE(desk.editor.draft().problems().size() == 1);
        const float before = desk.editor.camera(desk.layout()).pixels_per_unit;
        desk.push(EditorButton::show);
        CHECK(desk.editor.camera(desk.layout()).pixels_per_unit > before);
        CHECK(desk.layout().floor.contains(desk.at(cell(1, 1))));
    }
}

TEST_CASE("a problem that stops a station is listed before the missing stations, also on a phone") {
    Blueprint floor = walled_in();
    std::erase_if(floor.producers, [](const auto &producer) { return producer.model != Model::kuka; });
    const FloorEditor editor(floor);
    const auto &problems = editor.draft().problems();
    REQUIRE(problems.size() == 4);
    REQUIRE(!problem_text(floor, problems.front()).stops);
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto list = editor.problems({viewport, GifButton::shown});
        REQUIRE(list);
        REQUIRE(list->rows.size() >= 2);
        CHECK(list->rows.front().stops);
        CHECK(problems[list->rows.front().problem].cell.has_value());
        CHECK(!list->rows[1].stops);
        CHECK(list->rows.size() + list->hidden == problems.size());
    }
}

TEST_CASE("the editor counts what stands on the floor") {
    const Desk desk{desktop};
    CHECK(desk.editor.status() == "EDITING 4 STATIONS 3 MOVERS 0 WALLS");
    CHECK(desk.editor.counts() == "4 stations, 3 movers");
}

TEST_CASE("NEW FLOOR opens the editor, and everything in it has a card") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        Screen screen(viewport);
        screen.open_editor();
        CHECK(unexplained(*screen.session) == 0);
        for (const auto card : {"edit", "name", "floor", "kuka", "staubli", "viper", "manuel", "mover",
                                "wall", "stop", "size", "undo", "redo", "run", "status"})
            CHECK_MESSAGE(shows(*screen.session, std::string("i4sim.editor.") + card), card);
        if (!shows(*screen.session, "i4sim.editor.columns"))
            screen.click("i4sim.editor.size");
        CHECK(shows(*screen.session, "i4sim.editor.columns"));
        CHECK(shows(*screen.session, "i4sim.editor.rows"));
        screen.click("i4sim.editor.kuka");
        for (const auto card : {"piece", "turn", "copy", "delete", "close"})
            CHECK_MESSAGE(shows(*screen.session, std::string("i4sim.editor.") + card), card);
        screen.click("i4sim.editor.delete");
        CHECK(shows(*screen.session, "i4sim.editor.problems"));
        CHECK(unexplained(*screen.session) == 0);
        screen.input.tap(Key::control);
        screen.frames();
        CHECK(shows(*screen.session, "i4sim.editor.leave"));
        CHECK(unexplained(*screen.session) == 0);
    }
}

TEST_CASE("a finger opens the editor and edits on a phone") {
    Screen screen(phone);
    const auto tap = [&](std::string_view card, std::size_t nth = 0) {
        const auto rect = rect_of(*screen.session, card, nth);
        CAPTURE(card);
        REQUIRE(rect.has_value());
        screen.input.touch_tap(1, rect->center());
        screen.frames(10);
    };
    tap("i4sim.screen.new_floor");
    if (!screen.editing())
        tap("i4sim.screen.new_floor");
    REQUIRE(screen.editing());
    tap("i4sim.editor.kuka");
    CHECK(shows(*screen.session, "i4sim.editor.turn"));
    tap("i4sim.editor.delete");
    CHECK(shows(*screen.session, "i4sim.editor.problems"));
    tap("i4sim.editor.undo");
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.problems"));
    tap("i4sim.editor.run");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}

TEST_CASE("a run comes back to the same floor, history and selection") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        Screen screen(viewport);
        screen.open_editor();
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        screen.click("i4sim.editor.kuka");
        CHECK(shows(*screen.session, "i4sim.editor.turn"));
        screen.click("i4sim.editor.run");
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
        screen.frames(20);
        CHECK(unexplained(*screen.session) == 0);
        screen.input.tap(Key::control);
        screen.frames();
        CHECK(shows(*screen.session, "i4sim.editor.back"));
        screen.click("i4sim.editor.back");
        CHECK(screen.editing());
        CHECK(shows(*screen.session, "i4sim.editor.turn"));
        screen.click("i4sim.editor.close");
        CHECK(shows(*screen.session, "i4sim.editor.problems"));
        screen.click("i4sim.editor.undo");
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.problems"));
    }
}

TEST_CASE("Ctrl with a key edits, and Ctrl alone still opens the settings") {
    Screen screen(desktop);
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    REQUIRE(shows(*screen.session, "i4sim.editor.problems"));
    const auto chord = [&](Key key) {
        screen.input.press(Key::control);
        screen.frames(2);
        screen.input.tap(key);
        screen.frames(2);
        screen.input.release(Key::control);
        screen.frames(2);
    };
    chord(Key::z);
    CHECK_FALSE(shows(*screen.session, "i4sim.settings.panel"));
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.problems"));
    chord(Key::y);
    CHECK_FALSE(shows(*screen.session, "i4sim.settings.panel"));
    CHECK(shows(*screen.session, "i4sim.editor.problems"));
    screen.input.tap(Key::control);
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.settings.panel"));
    chord(Key::z);
    screen.input.tap(Key::control);
    screen.frames();
    CHECK_FALSE(shows(*screen.session, "i4sim.settings.panel"));
    CHECK_MESSAGE(shows(*screen.session, "i4sim.editor.problems"), "an open panel keeps the floor as it is");
}

TEST_CASE("explain mode reads the editor and changes nothing") {
    Screen screen(desktop);
    screen.open_editor();
    screen.click("i4sim.hud.help");
    REQUIRE(screen.session->explaining());
    screen.click("i4sim.editor.run");
    CHECK(screen.editing());
    screen.click("i4sim.editor.kuka");
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.turn"));
    screen.click("i4sim.hud.help");
    CHECK_FALSE(screen.session->explaining());
    screen.click("i4sim.editor.run");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}

namespace {
constexpr std::array screens{desktop,        phone,           Vec2{844, 390}, Vec2{1920, 1080},
                             Vec2{320, 568}, Vec2{768, 1024}, Vec2{1024, 768}};

bool same_state(const Desk &a, const Desk &b) {
    const auto &first = a.editor.draft(), &second = b.editor.draft();
    return a.ran == b.ran && first.recorded() == second.recorded() && first.tool() == second.tool() &&
           first.selected() == second.selected() && first.message() == second.message() &&
           a.editor.controls(a.viewport, GifButton::shown).size() ==
               b.editor.controls(b.viewport, GifButton::shown).size();
}

void check_editor(const Desk &desk) {
    const auto &draft = desk.editor.draft();
    CHECK_NOTHROW(check_blueprint(draft.recorded()));
    CHECK(draft.problems() == floor_problems(draft.recorded()));
    const auto layout = desk.layout();
    const Vec2 size = draft.shown().dimension, corner = desk.at({0, 0}), far = desk.at(size);
    const Vec2 middle = layout.floor.center();
    const bool whole = layout.floor.contains(corner) && layout.floor.contains(far);
    const bool over = corner.x <= middle.x + 0.5f && corner.y <= middle.y + 0.5f &&
                      far.x >= middle.x - 0.5f && far.y >= middle.y - 0.5f;
    CHECK_MESSAGE((whole || over), "the floor is out of sight");
}
}

TEST_CASE("a finger presses every button that the mouse does, on small and dense screens too") {
    for (const Vec2 viewport : screens)
        for (const float density : {1.f, 2.f, 3.f}) {
            CAPTURE(viewport.x);
            CAPTURE(viewport.y);
            CAPTURE(density);
            Desk start{viewport};
            start.tap(start.at(cell(1, 0)));
            start.push(EditorButton::turn);
            start.push(EditorButton::turn);
            start.push(EditorButton::undo);
            if (!start.layout().wide)
                start.push(EditorButton::size);
            const auto all = start.editor.controls(viewport, GifButton::shown);
            REQUIRE(all.size() == floor_tools.size() + (start.layout().wide ? 11 : 12));
            for (const auto &control : all) {
                CAPTURE(int(control.button));
                CAPTURE(control.index);
                Desk mouse = start, finger = start;
                mouse.tap(control.rect.center());
                finger.touch = true;
                finger.density = density;
                finger.tap(control.rect.center());
                CHECK(same_state(mouse, finger));
                CHECK_FALSE(same_state(finger, start));
            }
        }
}

TEST_CASE("a press belongs to where it began") {
    for (Desk desk : desks) {
        CAPTURE(desk.viewport.x);
        CAPTURE(desk.touch);
        const auto before = desk.floor();
        const auto hold = [&](Vec2 from, Vec2 to) {
            if (desk.touch)
                desk.input.touch_down(1, from);
            else
                desk.input.move_to(from).press_button(MouseButton::left);
            desk.frame();
            if (desk.touch)
                desk.input.touch_move(1, to);
            else
                desk.input.move_to(to);
            desk.frame();
            if (desk.touch)
                desk.input.touch_up(1);
            else
                desk.input.release_button(MouseButton::left);
            desk.frame(3);
        };
        const Vec2 run = desk.control(EditorButton::run)->rect.center();
        hold(desk.at(cell(1, 0)), run);
        CHECK_FALSE_MESSAGE(desk.ran, "a piece let go over RUN does not run");
        CHECK(desk.floor() == before);
        CHECK(desk.editor.draft().message() == refusal_message(EditRefusal::outside_floor));
        desk.choose(FloorTool::wall);
        hold(desk.control(EditorButton::tool, std::size_t(FloorTool::kuka))->rect.center(),
             desk.at(cell(6, 2)));
        CHECK_MESSAGE(desk.floor() == before, "a press on the list draws nothing on the floor");
        desk.tap(desk.layout().name.center());
        CHECK(desk.floor() == before);
        CHECK_FALSE(desk.editor.draft().can_undo());
    }
}

TEST_CASE("after a zoom at any size the pointer edits the cell under it") {
    for (const Vec2 viewport : screens) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        Desk desk{viewport};
        desk.choose(FloorTool::wall);
        desk.input.move_to(desk.at(cell(6, 2))).scroll(4);
        desk.frame();
        desk.tap(desk.at(cell(6, 2)));
        REQUIRE(desk.floor().zones.size() == 1);
        const auto &wall = desk.floor().zones.front();
        CHECK(wall.position + wall.dimension / 2 == cell(6, 2));
        desk.push(EditorButton::undo);
        CHECK(desk.floor() == starting_floor("MY FLOOR 1"));
    }
}

TEST_CASE("any row of clicks, fingers, keys and window sizes leaves a valid floor that stays in sight") {
    enum class Hand { mouse, finger, both };
    for (const auto hand : {Hand::mouse, Hand::finger, Hand::both})
        for (const std::uint32_t seed : {1u, 2u}) {
            CAPTURE(int(hand));
            CAPTURE(seed);
            std::mt19937 random(seed);
            const auto below = [&random](int bound) { return kinetra::uniform_index(random, bound); };
            Desk desk{desktop};
            const auto anywhere = [&] {
                const int choice = below(20);
                if (choice < 13) {
                    const auto size = floor_size(desk.floor());
                    const int column = below(size.columns);
                    return desk.at(cell(column, below(size.rows)));
                }
                const auto all = desk.editor.controls(desk.viewport, GifButton::shown);
                if (choice < 19)
                    return all[std::size_t(below(int(all.size())))].rect.center();
                const float x = kinetra::uniform_between(random, -20, desk.viewport.x + 20);
                return Vec2{x, kinetra::uniform_between(random, -20, desk.viewport.y + 20)};
            };
            constexpr std::array keys{Key::z,         Key::y,      Key::z,     Key::del,
                                      Key::backspace, Key::escape, Key::shift, Key::f};
            bool pressed = false, right = false, control = false;
            std::array<bool, 2> fingers{};
            std::size_t edits = 0;
            for (int turn = 0; turn < 1200; ++turn) {
                CAPTURE(turn);
                const auto before = desk.floor();
                const int action = below(24);
                if (action < 16) {
                    if (hand == Hand::mouse || (hand == Hand::both && below(2) == 0)) {
                        desk.input.move_to(anywhere());
                        if (action < 12) {
                            if (pressed)
                                desk.input.release_button(MouseButton::left);
                            else
                                desk.input.press_button(MouseButton::left);
                            pressed = !pressed;
                        }
                    } else {
                        const auto finger = std::size_t(below(6) == 0);
                        const auto id = std::int64_t(finger) + 1;
                        if (!fingers[finger])
                            desk.input.touch_down(id, anywhere());
                        else if (action < 6)
                            desk.input.touch_move(id, anywhere());
                        else
                            desk.input.touch_up(id);
                        fingers[finger] = !fingers[finger] || action < 6;
                    }
                } else if (action == 16)
                    desk.input.scroll(kinetra::uniform_between(random, -3, 3));
                else if (action == 17) {
                    if (right)
                        desk.input.release_button(MouseButton::right);
                    else
                        desk.input.press_button(MouseButton::right);
                    right = !right;
                } else if (action == 18) {
                    if (control)
                        desk.input.release(Key::control);
                    else
                        desk.input.press(Key::control);
                    control = !control;
                } else if (action == 19)
                    desk.input.tap(keys[std::size_t(below(int(keys.size())))]);
                else if (action == 20)
                    desk.viewport = screens[std::size_t(below(int(screens.size())))];
                desk.frame();
                edits += desk.floor() != before ? std::size_t{1} : std::size_t{0};
                check_editor(desk);
            }
            CHECK(edits > 10);
        }
}

TEST_CASE("every card beside NEW FLOOR on the first page loads the floor that it names") {
    const auto cards = catalog_cards(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR);
    const std::size_t scenes = count_shown(*Screen(desktop).session, "i4sim.screen.scene");
    REQUIRE(scenes > 1);
    for (std::size_t nth = 0; nth < scenes; ++nth) {
        CAPTURE(nth);
        Screen screen(desktop);
        screen.open("i4sim.screen.scene", nth);
        screen.click("i4sim.floor.run");
        CHECK(screen.session->status().starts_with(load_blueprint(cards[nth].path).name));
    }
}

TEST_CASE("the editor has a card for everything on small and large screens, with a problem and a selection") {
    for (const Vec2 viewport : screens) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        Screen screen(viewport);
        screen.open_editor();
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        CHECK(shows(*screen.session, "i4sim.editor.problems"));
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.editor.kuka");
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.editor.run");
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
    }
}

TEST_CASE("the editing keys change nothing while the floor runs") {
    Screen screen(desktop);
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    screen.click("i4sim.editor.kuka");
    screen.click("i4sim.editor.run");
    REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
    screen.input.tap(Key::del);
    screen.frames();
    screen.input.press(Key::control).tap(Key::z);
    screen.frames();
    screen.input.release(Key::control);
    screen.frames();
    if (!shows(*screen.session, "i4sim.editor.back")) {
        screen.input.tap(Key::control);
        screen.frames();
    }
    screen.click("i4sim.editor.back");
    REQUIRE(screen.editing());
    CHECK_MESSAGE(shows(*screen.session, "i4sim.editor.turn"), "the Kuka is still there and selected");
    screen.click("i4sim.editor.close");
    CHECK_MESSAGE(shows(*screen.session, "i4sim.editor.problems"), "the Viper is still gone");
}

TEST_CASE("a shipped blueprint after a floor of your own goes back to the blueprints, not to the editor") {
    Screen screen(desktop);
    screen.open_editor();
    screen.click("i4sim.editor.run");
    screen.input.tap(Key::control);
    screen.frames();
    screen.click("i4sim.editor.back");
    REQUIRE(screen.editing());
    screen.input.tap(Key::control);
    screen.frames();
    screen.click("i4sim.editor.leave");
    REQUIRE(screen.session->status() == "Loadscreen");
    screen.open("i4sim.screen.scene");
    screen.click("i4sim.floor.run");
    REQUIRE(screen.session->status() != "Loadscreen");
    CHECK(screen.session->status().find("MY FLOOR 1") == std::string::npos);
    screen.input.tap(Key::control);
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.settings.blueprints"));
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.back"));
    screen.click("i4sim.settings.blueprints");
    CHECK(screen.session->status() == "Loadscreen");
}

TEST_CASE("Delete, Backspace and Escape reach the editor through the session") {
    for (const Key key : {Key::del, Key::backspace}) {
        CAPTURE(int(key));
        Screen screen(desktop);
        screen.open_editor();
        screen.click("i4sim.editor.viper");
        screen.input.tap(key);
        screen.frames();
        CHECK(shows(*screen.session, "i4sim.editor.problems"));
        CHECK_FALSE(shows(*screen.session, "i4sim.editor.turn"));
    }
    Screen screen(desktop);
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    REQUIRE(shows(*screen.session, "i4sim.editor.turn"));
    screen.input.tap(Key::escape);
    screen.frames();
    CHECK(screen.editing());
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.turn"));
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.problems"));
}

TEST_CASE("each RUN starts the floor as it is now") {
    Screen screen(desktop);
    screen.open_editor();
    for (const std::string_view piece : {"i4sim.editor.viper", "i4sim.editor.kuka"}) {
        CAPTURE(piece);
        const auto stations = [&] { return count_shown(*screen.session, "i4sim.editor.stop"); };
        const auto before = stations();
        screen.click(piece);
        screen.click("i4sim.editor.delete");
        CHECK(stations() == before - 1);
        const std::string_view from_start = "i4sim.editor.from_start";
        screen.click(shows(*screen.session, from_start) ? from_start : "i4sim.editor.run");
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
        const auto running =
            std::ranges::count_if(screen.session->explained().entries(),
                                  [](const auto &entry) { return entry.card == "i4sim.object.producer"; });
        CHECK(std::size_t(running) == before - 1);
        screen.input.tap(Key::control);
        screen.frames();
        screen.click("i4sim.editor.back");
        REQUIRE(screen.editing());
        CHECK(stations() == before - 1);
        screen.click("i4sim.editor.floor");
    }
}

TEST_CASE("SETTINGS, its panel and ? click in the editor as they do in a run") {
    for (const bool running : {true, false})
        for (const std::string_view press :
             {"i4sim.settings.settings_button", "i4sim.settings.resume", "i4sim.hud.help", "leave"}) {
            CAPTURE(running);
            CAPTURE(press);
            Screen screen(desktop);
            screen.open_editor();
            if (running)
                screen.click("i4sim.editor.run");
            if (press == "i4sim.settings.resume" || press == "leave") {
                screen.input.tap(Key::control);
                screen.frames();
            }
            const auto before = screen.session->sounds().size();
            if (press == "leave")
                screen.click(running ? "i4sim.editor.back" : "i4sim.editor.leave");
            else
                screen.click(press);
            CHECK(screen.session->sounds().size() == before + 1);
        }
}

TEST_CASE("the editor goes on in a window of any size, down to one pixel") {
    for (const Vec2 tiny :
         {Vec2{1280, 24}, Vec2{1280, 25}, Vec2{1280, 1}, Vec2{1, 1}, Vec2{24, 1280}, Vec2{1, 1280}}) {
        CAPTURE(tiny.x);
        CAPTURE(tiny.y);
        Screen screen(desktop);
        screen.open_editor();
        screen.click("i4sim.editor.kuka");
        screen.camera.viewport = tiny;
        CHECK_NOTHROW(screen.frames());
        CHECK_NOTHROW(screen.input.move_to(tiny / 2).click());
        CHECK_NOTHROW(screen.frames());
        screen.camera.viewport = desktop;
        screen.frames();
        CHECK(screen.editing());
        CHECK(shows(*screen.session, "i4sim.editor.run"));
    }
}

TEST_CASE("a finger that lands while another lifts is followed") {
    Desk desk{phone, true};
    const auto tool = desk.control(EditorButton::tool, std::size_t(FloorTool::wall));
    REQUIRE(tool);
    desk.input.touch_down(1, tool->rect.center());
    desk.frame();
    desk.input.touch_up(1);
    desk.input.touch_down(2, desk.at(cell(6, 2)));
    desk.frame();
    CHECK(desk.editor.draft().tool() == FloorTool::wall);
    desk.input.touch_up(2);
    desk.frame(2);
    CHECK(desk.floor().zones.size() == 1);
}

TEST_CASE("a finger that lands on the floor while another presses RUN draws nothing, also after the run") {
    Desk desk{phone, true};
    const auto tool = desk.control(EditorButton::tool, std::size_t(FloorTool::wall));
    const auto run_button = desk.control(EditorButton::run);
    REQUIRE((tool && run_button));
    desk.input.touch_tap(1, tool->rect.center());
    desk.frame(2);
    REQUIRE(desk.editor.draft().tool() == FloorTool::wall);
    desk.input.touch_down(2, run_button->rect.center());
    desk.frame();
    desk.input.touch_up(2);
    desk.input.touch_down(3, desk.at(cell(6, 2)));
    desk.frame();
    CHECK(desk.ran);
    CHECK(desk.floor().zones.empty());
    desk.input.touch_up(3);
    desk.input.next_frame();
    desk.input.move_to(desk.at(cell(2, 2)));
    desk.frame(2);
    CHECK(desk.floor().zones.empty());
    CHECK_FALSE(desk.editor.draft().can_undo());
}

TEST_CASE("the editor and its run have their own EXIT card, and only the run has DEBUG") {
    Screen screen(desktop);
    screen.open_editor();
    CHECK(shows(*screen.session, "i4sim.settings.settings_button"));
    CHECK_FALSE(shows(*screen.session, "i4sim.settings.debug_button"));
    screen.input.tap(Key::control);
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.editor.exit"));
    CHECK_FALSE(shows(*screen.session, "i4sim.settings.exit"));
    screen.input.tap(Key::control);
    screen.frames();
    screen.click("i4sim.editor.run");
    CHECK(shows(*screen.session, "i4sim.settings.debug_button"));
    screen.input.tap(Key::control);
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.editor.exit"));
}

TEST_CASE("on a phone the card of a piece takes the place of the problems, and the line still counts them") {
    Screen screen(phone);
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    CHECK(shows(*screen.session, "i4sim.editor.problems"));
    screen.click("i4sim.editor.kuka");
    CHECK_FALSE(shows(*screen.session, "i4sim.editor.problems"));
    CHECK(shows(*screen.session, "i4sim.editor.delete"));
    Desk desk{phone};
    desk.tap(desk.at(cell(5, 4)));
    desk.push(EditorButton::remove);
    desk.tap(desk.at(cell(1, 0)));
    REQUIRE(desk.editor.draft().selected().has_value());
    CHECK(desk.editor.counts() == "3 stations, 3 movers, 1 problem");
}

TEST_CASE(
    "a finger on the third card and Enter load the first scene, at the places that the web check taps") {
    for (const Vec2 viewport : {phone, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Screen screen(viewport);
        screen.input.touch_tap(1, viewport.x > viewport.y ? Vec2{viewport.x * 0.6f, viewport.y * 0.5f}
                                                          : Vec2{viewport.x * 0.35f, viewport.y * 0.6f});
        screen.frames(10);
        screen.input.tap(Key::enter);
        screen.frames(10);
        screen.input.tap(Key::enter);
        screen.frames(60);
        CHECK(screen.session->status().starts_with(
            load_blueprint(catalog_cards(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR).front().path).name));
    }
}

TEST_CASE("a button of the editor clicks once, and a press on the floor is silent") {
    Screen screen(desktop);
    screen.open_editor();
    const auto before = screen.session->sounds().size();
    screen.click("i4sim.editor.floor");
    CHECK(screen.session->sounds().size() == before);
    screen.click("i4sim.editor.columns");
    CHECK(screen.session->sounds().size() == before + 1);
}

TEST_CASE("CONTINUE and FROM 0:00 lie over nothing in any window, with a piece chosen and with problems") {
    const auto run = run_for(200);
    for (const bool chosen : {false, true})
        for (const bool broken : {false, true}) {
            CAPTURE(chosen);
            CAPTURE(broken);
            Desk desk{desktop};
            desk.editor = FloorEditor(starting_floor(std::string(30, 'W')));
            desk.editor.hold_run(run);
            const auto choose = [&desk](std::size_t station) {
                const auto view = desk.editor.layout(desktop, GifButton::shown);
                desk.tap(desk.editor.screen_point(view, desk.floor().producers.at(station).position));
                REQUIRE(desk.editor.draft().selected().has_value());
            };
            if (broken) {
                choose(0);
                desk.push(EditorButton::remove);
                REQUIRE_FALSE(desk.editor.draft().problems().empty());
            }
            if (chosen)
                choose(1);
            REQUIRE(desk.editor.draft().selected().has_value() == chosen);
            for (float width = 320; width <= 1920; width += 100)
                for (float height = 240; height <= 1200; height += 80) {
                    const Vec2 viewport{width, height};
                    check_controls(desk.editor, viewport);
                    const auto layout = desk.editor.layout(viewport, GifButton::shown);
                    REQUIRE(layout.from_start.has_value());
                    for (const Rect button : {layout.run, *layout.from_start}) {
                        if (const auto card = desk.editor.card(layout))
                            CHECK_FALSE(overlap(card->panel, button));
                        if (const auto list = desk.editor.problems(layout))
                            CHECK_FALSE(overlap(list->panel, button));
                    }
                }
        }
}

TEST_CASE("the orders under way are the ones that a mover has now: none, ONE ORDER, and no finished one") {
    auto floor = starting_floor("MY FLOOR 1");
    floor.movers.resize(1);
    Simulation run(floor, 42);
    run.run();
    std::array<bool, 2> seen{};
    const auto look = [&] {
        const bool busy = run.fleet().movers.at(0).product.has_value();
        seen.at(std::size_t(busy)) = true;
        FloorEditor editor(floor);
        editor.hold_run(std::make_shared<const Simulation>(run));
        CHECK(editor.status().find(busy ? " 1 MOVER 1 ORDER UNDER WAY" : " 1 MOVER 0 ORDERS UNDER WAY") !=
              std::string::npos);
    };
    run.tick();
    look();
    const auto finished = [&run] { return run.production().completed_products().size(); };
    for (int tick = 0; tick < 60000 && finished() < 2; ++tick) {
        const auto before = finished();
        const bool busy = run.fleet().movers.at(0).product.has_value();
        run.tick();
        if (finished() != before || run.fleet().movers.at(0).product.has_value() != busy)
            look();
    }
    CHECK(finished() == 2);
    look();
    CHECK(seen == std::array{true, true});
}

TEST_CASE("an order that lost its mover waits, and is not under way in the next pause") {
    const auto floor = starting_floor("MY FLOOR 1");
    Simulation run(floor, 42);
    run.run();
    const auto carried = [&run] {
        return std::ranges::all_of(run.fleet().movers,
                                   [](const auto &mover) { return mover.product.has_value(); });
    };
    for (int tick = 0; tick < 20000 && !carried(); ++tick)
        run.tick();
    REQUIRE(carried());
    auto fewer = floor;
    fewer.movers.clear();
    const auto changed = std::make_shared<const Simulation>(changed_floor(run, fewer));
    const auto &orders = changed->production().products();
    REQUIRE(std::ranges::count_if(orders, [](const Product &order) { return !order.mover; }) > 0);
    FloorEditor editor(fewer);
    editor.hold_run(changed);
    CHECK(editor.status().find(" 0 MOVERS 0 ORDERS UNDER WAY") != std::string::npos);
}
