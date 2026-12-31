#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/compare.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/session.h"
#include "i4sim/testing/showcase.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/side_by_side.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <memory>
#include <string>

using i4sim::CompareChoice;
using kinetra::Key;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra::ui::Rect;

namespace {
constexpr std::array windows{Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}};

bool inside(Rect inner, Vec2 window) {
    return inner.left() >= 0 && inner.top() >= 0 && inner.right() <= window.x && inner.bottom() <= window.y;
}

kinetra::Input frame(SyntheticInput &input) {
    return input.next_frame();
}

bool comparing(kinetra_lab::Session &session) {
    return session.status().find(" | COMPARE ") != std::string::npos;
}

bool choosing(kinetra_lab::Session &session) {
    return session.status().find(" | CHOOSING") != std::string::npos;
}
}

TEST_CASE("COMPARE sits in the toolbar right of REPORT and inside the window at every size") {
    const auto cell = i4sim::compare_button_rect();
    const auto report = i4sim::report_button_rect();
    CHECK(cell.left() >= report.right());
    CHECK(cell.top() == doctest::Approx(report.top()));
    CHECK(cell.size.y == doctest::Approx(report.size.y));
    CHECK(cell.bottom() <= kinetra::SettingsOverlay::toolbar_height);
    for (const auto window : windows)
        CHECK(inside(cell, window));
}

TEST_CASE("REPORT, COMPARE and the chooser make room for the GIF button at every size (#498)") {
    constexpr auto shown = kinetra::GifButton::shown;
    const auto report = i4sim::report_button_rect(shown), cell = i4sim::compare_button_rect(shown);
    CHECK(report.left() >= kinetra::SettingsOverlay::debug_cell(shown).right());
    CHECK(cell.left() >= report.right());
    for (const auto window : windows) {
        CAPTURE(window.x);
        CHECK(inside(cell, window));
        const auto layout = i4sim::chooser_layout(window, shown);
        CHECK(inside(layout.panel, window));
        CHECK(layout.panel.left() <= cell.left());
    }
}

TEST_CASE("the chooser hangs from COMPARE and its rows and START fit a finger inside the window") {
    for (const auto window : windows) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        const auto layout = i4sim::chooser_layout(window);
        CHECK(inside(layout.panel, window));
        CHECK(inside(layout.start, window));
        CHECK(layout.panel.top() >= kinetra::SettingsOverlay::toolbar_height);
        REQUIRE(layout.rows.size() == i4sim::compare_choices.size());
        for (std::size_t i = 0; i < layout.rows.size(); ++i) {
            CHECK(inside(layout.rows[i], window));
            CHECK(layout.rows[i].size.y >= 32);
            if (i > 0)
                CHECK(layout.rows[i].top() >= layout.rows[i - 1].bottom());
        }
        CHECK(layout.start.top() >= layout.rows.back().bottom());
        CHECK(layout.start.size.y >= 32);
    }
}

TEST_CASE("COMPARE and START stand where web_smoke.mjs taps them on a phone") {
    constexpr auto shown = kinetra::GifButton::shown;
    struct Phone {
        Vec2 window;
        Rect start;
    };
    constexpr std::array phones{Phone{{390, 844}, {{74, 306}, {296, 36}}},
                                Phone{{844, 390}, {{241, 306}, {296, 36}}}};
    for (const auto &phone : phones) {
        CAPTURE(phone.window.x);
        const auto cell = i4sim::compare_button_rect(shown, phone.window.x);
        CHECK(cell.left() == 229);
        CHECK(cell.top() == 3);
        CHECK(cell.size.x == 70);
        CHECK(cell.size.y == 18);
        const auto start = i4sim::chooser_layout(phone.window, shown).start;
        CHECK(start.left() == phone.start.left());
        CHECK(start.top() == phone.start.top());
        CHECK(start.size.x == phone.start.size.x);
        CHECK(start.size.y == phone.start.size.y);
    }
}

TEST_CASE("the chooser answers the keys: down and up choose, Enter starts, Escape closes") {
    i4sim::CompareChooser chooser;
    SyntheticInput input;
    CHECK_FALSE(chooser.update(frame(input.tap(Key::enter)), windows[0]));
    chooser.show(true);
    CHECK_FALSE(chooser.update(frame(input.tap(Key::down)), windows[0]));
    CHECK_FALSE(chooser.update(frame(input.tap(Key::down)), windows[0]));
    CHECK_FALSE(chooser.update(frame(input.tap(Key::up)), windows[0]));
    CHECK(chooser.choice() == CompareChoice::steering);
    CHECK_FALSE(chooser.update(frame(input.tap(Key::up)), windows[0]));
    CHECK_FALSE(chooser.update(frame(input.tap(Key::up)), windows[0]));
    CHECK(chooser.choice() == i4sim::compare_choices.back());
    const auto started = chooser.update(frame(input.tap(Key::enter)), windows[0]);
    REQUIRE(started);
    CHECK(*started == i4sim::compare_choices.back());
    CHECK_FALSE(chooser.shown());
    chooser.show(true);
    CHECK_FALSE(chooser.update(frame(input.tap(Key::escape)), windows[0]));
    CHECK_FALSE(chooser.shown());
}

TEST_CASE("the chooser answers a click and a tap on a row and on START at every size") {
    for (const auto window : windows) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        const auto layout = i4sim::chooser_layout(window);
        i4sim::CompareChooser mouse;
        mouse.show(true);
        SyntheticInput clicks;
        CHECK_FALSE(mouse.update(frame(clicks.move_to(layout.rows[3].center()).click()), window));
        CHECK(mouse.choice() == i4sim::compare_choices[3]);
        CHECK(mouse.shown());
        const auto clicked = mouse.update(frame(clicks.move_to(layout.start.center()).click()), window);
        REQUIRE(clicked);
        CHECK(*clicked == i4sim::compare_choices[3]);

        i4sim::CompareChooser touch;
        touch.show(true);
        SyntheticInput taps;
        CHECK_FALSE(touch.update(frame(taps.touch_down(1, layout.rows[5].center())), window));
        CHECK_FALSE(touch.update(frame(taps.touch_up(1)), window));
        CHECK(touch.choice() == i4sim::compare_choices[5]);
        std::optional<CompareChoice> tapped =
            touch.update(frame(taps.touch_down(2, layout.start.center())), window);
        if (!tapped)
            tapped = touch.update(frame(taps.touch_up(2)), window);
        REQUIRE(tapped);
        CHECK(*tapped == i4sim::compare_choices[5]);
    }
}

TEST_CASE("a tap outside the chooser closes it, and a tap on COMPARE leaves it to the session") {
    const auto window = windows[2];
    i4sim::CompareChooser chooser;
    chooser.show(true);
    SyntheticInput input;
    CHECK_FALSE(chooser.update(frame(input.touch_tap(1, i4sim::compare_button_rect().center())), window));
    CHECK(chooser.shown());
    CHECK(chooser.covers(i4sim::chooser_layout(window).panel.center(), window));
    CHECK_FALSE(chooser.update(frame(input.touch_tap(2, Vec2{window.x / 2, window.y - 20})), window));
    CHECK_FALSE(chooser.shown());
    CHECK_FALSE(chooser.covers(i4sim::chooser_layout(window).panel.center(), window));
}

TEST_CASE("the side-by-side view draws both halves and the measures between them at every size") {
    i4sim::BlueprintSession leader(42, true, 200);
    REQUIRE(leader.load(i4sim::test::blueprint_directory() / "3840x2400.json"));
    i4sim::CompareView view;
    view.start(leader, CompareChoice::guarantee);
    REQUIRE(view.comparing());
    for (int i = 0; i < 40; ++i) {
        leader.advance(1.0 / 60);
        view.advance(leader, 1.0 / 60);
        REQUIRE(view.run()->ticks() == leader.simulation().ticks());
    }
    REQUIRE(view.measures().size() == 5);
    CHECK(view.heading().rfind("SEED 42", 0) == 0);
    for (const auto window : windows) {
        kinetra::Runtime runtime("i4sim compare", int(window.x), int(window.y));
        runtime.poll(false);
        runtime.camera.viewport = window;
        kinetra::Camera2D half = runtime.camera;
        half.position = {leader.simulation().blueprint().dimension.x / 2,
                         -leader.simulation().blueprint().dimension.y / 2};
        runtime.begin(i4sim::world_background);
        view.draw(runtime, leader.simulation(), half);
        view.chooser().draw(runtime, leader.simulation().motion_settings());
        i4sim::draw_compare_button(runtime, true, false);
        runtime.end();
        CHECK(runtime.camera.viewport.x == doctest::Approx(window.x));
    }
    view.end();
    CHECK_FALSE(view.comparing());
    CHECK(view.measures().empty());
}

TEST_CASE("a tag names every setting in which the two runs differ, the chosen one first") {
    i4sim::MotionSettings a;
    a.profile = i4sim::SteeringProfile::reciprocal;
    a.geometry.guaranteed_avoidance = true;
    const auto b = i4sim::compared(a, CompareChoice::steering);
    CHECK(i4sim::compare_tag(CompareChoice::steering, a, b) ==
          "STEERING  RECIPROCAL  GUARANTEED AVOIDANCE  ON");
    CHECK(i4sim::compare_tag(CompareChoice::steering, b, a) ==
          "STEERING  ORIGINAL  GUARANTEED AVOIDANCE  OFF");
    const auto c = i4sim::compared(a, CompareChoice::make_way);
    CHECK(i4sim::compare_tag(CompareChoice::make_way, c, a) ==
          i4sim::compare_tag(CompareChoice::make_way, c));
}

TEST_CASE("keeping up brings B to A's tick and leaves the measures for the next refresh") {
    i4sim::BlueprintSession leader(42, true, 200);
    REQUIRE(leader.load(i4sim::test::showcase_blueprint("corridor-passing")));
    i4sim::CompareView view;
    view.start(leader, CompareChoice::junction_traffic);
    const auto heading = view.heading();
    for (int i = 0; i < 10; ++i) {
        leader.advance(1.0 / 60);
        view.keep_up(leader);
        CHECK(view.run()->ticks() == leader.simulation().ticks());
    }
    CHECK(leader.simulation().ticks() > 0);
    CHECK(view.heading() == heading);
}

TEST_CASE("both halves draw the same picture on the same tick, also between ticks at a low rate") {
    i4sim::BlueprintSession leader(42, true, 10);
    REQUIRE(leader.load(i4sim::test::showcase_blueprint("corridor-passing")));
    i4sim::CompareView view;
    view.start(leader, CompareChoice::make_way);
    const Vec2 window{1280, 800};
    kinetra::Runtime runtime("i4sim compare blend", int(window.x), int(window.y));
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = window;
    const auto layout = kinetra_lab::side_by_side(i4sim::compare_area(window));
    REQUIRE(layout.a.size.x == doctest::Approx(layout.b.size.x));
    kinetra::Camera2D half = runtime.camera;
    half.viewport = layout.a.size;
    half.pixels_per_unit = 4;
    int compared_frames = 0;
    for (int frame = 0; frame < 240; ++frame) {
        leader.advance(1.0 / 60);
        view.advance(leader, 1.0 / 60);
        REQUIRE(view.run()->ticks() == leader.simulation().ticks());
        const double blend = leader.simulation().interpolation();
        if (frame % 15 != 7 || !(blend > 0.05 && blend < 0.95))
            continue;
        const auto &a_movers = leader.simulation().fleet().movers;
        const auto &b_movers = view.run()->simulation().fleet().movers;
        REQUIRE(a_movers.size() == b_movers.size());
        bool same = true;
        for (std::size_t i = 0; i < a_movers.size(); ++i)
            same = same && a_movers[i].body.position == b_movers[i].body.position &&
                   a_movers[i].previous_position == b_movers[i].previous_position;
        REQUIRE_MESSAGE(same, "MAKE WAY changes nothing this early on corridor-passing");
        half.position = kinetra::flip_y(a_movers.front().body.position);
        runtime.begin(i4sim::world_background);
        view.draw(runtime, leader.simulation(), half);
        runtime.end();
        const auto &pixels = runtime.reader().frame();
        const Vec2 label = layout.a.size / 2;
        const auto on_label = [&](int x, int y) {
            return float(x) > label.x - 90 && float(x) < label.x + 90 && float(y) > label.y - 40 &&
                   float(y) < label.y + 4;
        };
        int differing = 0;
        for (int y = 40; y < int(layout.a.size.y) - 4; ++y)
            for (int x = 0; x < int(layout.a.size.x); ++x)
                differing +=
                    !on_label(x, y) && pixels.pixel(int(layout.a.left()) + x, int(layout.a.top()) + y) !=
                                           pixels.pixel(int(layout.b.left()) + x, int(layout.b.top()) + y);
        CAPTURE(frame);
        CAPTURE(blend);
        CHECK(differing == 0);
        ++compared_frames;
    }
    CHECK(compared_frames > 0);
}

TEST_CASE(
    "the session opens the chooser from COMPARE by C, a click and a tap, and END closes the comparison") {
    for (const auto window : windows) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        auto session = i4sim::create_session(42, i4sim::default_blueprint_directory(),
                                             i4sim::test::showcase_blueprint("corridor-passing"));
        kinetra::Camera2D camera;
        camera.viewport = window;
        SyntheticInput input;
        session->advance(0, frame(input), camera);
        REQUIRE_FALSE(session->status().starts_with("Loadscreen"));
        REQUIRE_FALSE(comparing(*session));

        session->advance(0, frame(input.tap(Key::c)), camera);
        CHECK(choosing(*session));
        session->advance(0, frame(input.tap(Key::c)), camera);
        CHECK_FALSE(choosing(*session));

        session->advance(0, frame(input.tap(Key::c)), camera);
        REQUIRE(choosing(*session));
        const bool running = session->status().find(" | RUNNING") != std::string::npos;
        session->advance(0, frame(input.tap(Key::enter)), camera);
        CHECK_FALSE(choosing(*session));
        CHECK(comparing(*session));
        CHECK_MESSAGE((session->status().find(" | RUNNING") != std::string::npos) == running,
                      "a comparison keeps the run going or paused as it was");
        for (int i = 0; i < 30; ++i)
            session->advance(1.0 / 60, frame(input), camera);
        CHECK(comparing(*session));
        session->advance(0, frame(input.tap(Key::c)), camera);
        CHECK_FALSE(comparing(*session));

        const auto button = i4sim::compare_button_rect().center();
        session->advance(0, frame(input.move_to(button).click()), camera);
        REQUIRE(choosing(*session));
        session->advance(0, frame(input.move_to(i4sim::chooser_layout(window).start.center()).click()),
                         camera);
        CHECK(comparing(*session));
        session->advance(0, frame(input.move_to(button).click()), camera);
        CHECK_FALSE(comparing(*session));
        CHECK_FALSE(choosing(*session));

        session->advance(0, frame(input.touch_tap(1, button)), camera);
        REQUIRE(choosing(*session));
        session->advance(0, frame(input.touch_tap(2, i4sim::chooser_layout(window).rows[1].center())),
                         camera);
        session->advance(0, frame(input.touch_tap(3, i4sim::chooser_layout(window).start.center())), camera);
        CHECK(comparing(*session));
        CHECK(session->status().find(" | COMPARE " + std::string(i4sim::compare_name(
                                                         i4sim::compare_choices[1]))) != std::string::npos);
        session->advance(0, frame(input.touch_tap(4, button)), camera);
        CHECK_FALSE(comparing(*session));
    }
}
