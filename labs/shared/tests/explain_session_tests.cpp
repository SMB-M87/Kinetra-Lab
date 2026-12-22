#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/view_mode.h>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using kinetra::SettingsOverlay;
using kinetra::Vec2;
using namespace kinetra_lab::testing;

constexpr Vec2 rest{600, 500};
constexpr ui::Rect settings_cell = SettingsOverlay::toolbar_cell(0, SettingsOverlay::settings_button_right);
constexpr ui::Rect debug_cell =
    SettingsOverlay::toolbar_cell(SettingsOverlay::help_button_right, SettingsOverlay::debug_button_right);

class ShownSession final : public kinetra_lab::Session {
  public:
    ui::ExplainRegistry shown;
    ui::CardCatalog catalog;
    std::vector<kinetra::Input> frames;
    std::vector<double> steps;
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    SettingsOverlay settings;

    explicit ShownSession(bool with_view = false)
        : settings{
              kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {}, {},
                                         with_view ? std::optional(kinetra::view_row(view)) : std::nullopt),
              &debug} {}

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        steps.push_back(elapsed);
        frames.push_back(input);
        settings.update(input, camera);
    }
    void render(kinetra::Runtime &) override {}
    std::string title() override { return "shown"; }
    std::string status() override { return {}; }
    const ui::ExplainRegistry &explained() const override { return shown; }
    const ui::CardCatalog &cards() const override { return catalog; }

    void show(ui::Rect rect, std::string_view card) { shown.add(rect, card); }
    void show_in_world(std::string_view card) {
        const std::array<Vec2, 1> core{Vec2{5, 5}};
        shown.add_world(core, 2, card);
    }
};

struct Fixture {
    ShownSession session;
    kinetra::SyntheticInput input;
    kinetra::Camera2D camera;

    explicit Fixture(bool with_view = false) : session(with_view) { camera.viewport = {1280, 800}; }
};

void show_three_buttons(ShownSession &session) {
    session.show(debug_cell, "t.debug");
    session.show(settings_cell, "t.settings");
    session.show(SettingsOverlay::help_rect(), "t.help");
}
}

TEST_CASE("run advances three frames of a sixtieth by default, or the number asked") {
    Fixture f;
    run(f.session, f.input, f.camera);
    CHECK(f.session.steps == std::vector<double>(3, 1.0 / 60));
    run(f.session, f.input, f.camera, 0);
    CHECK(f.session.steps.size() == 3);
    run(f.session, f.input, f.camera, 2);
    CHECK(f.session.steps.size() == 5);
}

TEST_CASE("rect_of and count_shown see a card's entries on the screen in order, never those in the world") {
    Fixture f;
    f.session.show_in_world("t.row");
    f.session.show({{10, 100}, {20, 10}}, "t.row");
    f.session.show({{10, 200}, {20, 10}}, "t.other");
    f.session.show({{10, 300}, {20, 10}}, "t.row");
    f.session.show_in_world("t.creature");

    REQUIRE(rect_of(f.session, "t.row").has_value());
    CHECK(rect_of(f.session, "t.row")->corner.y == 100);
    REQUIRE(rect_of(f.session, "t.row", 1).has_value());
    CHECK(rect_of(f.session, "t.row", 1)->corner.y == 300);
    CHECK_FALSE(rect_of(f.session, "t.row", 2).has_value());
    CHECK_FALSE(rect_of(f.session, "t.creature").has_value());
    CHECK(count_shown(f.session, "t.row") == 2);
    CHECK(count_shown(f.session, "t.creature") == 0);
    CHECK(count_shown(f.session, "t.absent") == 0);
}

TEST_CASE("shows sees a card on the screen and in the world, and only by its whole name") {
    Fixture f;
    CHECK_FALSE(shows(f.session, "t.row"));
    f.session.show({{10, 100}, {20, 10}}, "t.row");
    f.session.show_in_world("t.creature");
    CHECK(shows(f.session, "t.row"));
    CHECK(shows(f.session, "t.creature"));
    CHECK_FALSE(shows(f.session, "t.ro"));
    CHECK_FALSE(shows(f.session, "t.row.more"));
}

TEST_CASE("overlap needs a shared area on both axes: rectangles that only touch do not overlap") {
    const ui::Rect box{{10, 10}, {20, 20}};
    CHECK(overlap(box, box));
    for (const ui::Rect &crossing :
         {ui::Rect{{29, 29}, {20, 20}}, ui::Rect{{15, 15}, {2, 2}}, ui::Rect{{0, 15}, {100, 2}}}) {
        CHECK(overlap(box, crossing));
        CHECK(overlap(crossing, box));
    }
    for (const ui::Rect &apart : {ui::Rect{{30, 10}, {20, 20}}, ui::Rect{{10, 30}, {20, 20}},
                                  ui::Rect{{15, 50}, {5, 5}}, ui::Rect{{50, 15}, {5, 5}}}) {
        CHECK_FALSE(overlap(box, apart));
        CHECK_FALSE(overlap(apart, box));
    }
}

TEST_CASE("unexplained finds what is shown without a card in the session's own catalog") {
    Fixture f;
    f.session.catalog = ui::CardCatalog{
        {{.id = "t.row", .title = "Row", .what = "A row.", .why = {}, .try_this = {}, .source = {}}}};
    CHECK(unexplained(f.session) == 0);
    f.session.show({{10, 100}, {20, 10}}, "t.row");
    CHECK(unexplained(f.session) == 0);
    f.session.show({{10, 200}, {20, 10}}, "t.missing");
    CHECK(unexplained(f.session) == 1);
    f.session.show_in_world("t.nameless");
    CHECK(unexplained(f.session) == 2);
}

TEST_CASE("the toolbar is the row of cells left of its right edge, from left to right") {
    Fixture f;
    show_three_buttons(f.session);
    constexpr float right = SettingsOverlay::debug_button_right;
    f.session.show({{right, 0}, {50, SettingsOverlay::toolbar_height}}, "t.stats");
    f.session.show({{10, SettingsOverlay::toolbar_height}, {20, 10}}, "t.below");
    f.session.show_in_world("t.world");
    check_toolbar(f.session, {"t.settings", "t.help", "t.debug"});
    check_toolbar(f.session, {"t.settings", "t.help", "t.debug", "t.stats"}, right + 50);
    CHECK(toolbar(f.session).size() == 3);
    CHECK(toolbar(f.session, right + 50).size() == 4);
}

TEST_CASE("check_toolbar fails on a button it was not told of" * doctest::should_fail()) {
    Fixture f;
    show_three_buttons(f.session);
    check_toolbar(f.session, {"t.settings", "t.help"});
}

TEST_CASE("check_toolbar fails on an empty toolbar where buttons belong" * doctest::should_fail()) {
    Fixture f;
    check_toolbar(f.session, {"t.settings"});
}

TEST_CASE("check_toolbar fails on two buttons over each other" * doctest::should_fail()) {
    Fixture f;
    f.session.show(settings_cell, "t.settings");
    f.session.show({{SettingsOverlay::settings_button_right - 1, 0}, {20, 20}}, "t.help");
    check_toolbar(f.session, {"t.settings", "t.help"});
}

TEST_CASE("check_toolbar fails on a last button past the default edge" * doctest::should_fail()) {
    Fixture f;
    f.session.show({{100, 0}, {SettingsOverlay::debug_button_right - 100 + 1, 20}}, "t.debug");
    check_toolbar(f.session, {"t.debug"});
}

TEST_CASE("check_toolbar fails on a last button past the edge it is given" * doctest::should_fail()) {
    Fixture f;
    f.session.show({{180, 0}, {21, 20}}, "t.stats");
    check_toolbar(f.session, {"t.stats"}, 200);
}

TEST_CASE("click_card clicks the asked entry's centre in one frame, then leaves the pointer at rest") {
    Fixture f;
    f.session.show_in_world("t.row");
    f.session.show({{10, 100}, {20, 10}}, "t.row");
    f.session.show({{10, 300}, {20, 10}}, "t.row");
    for (const auto &[nth, centre] :
         {std::pair{std::size_t{0}, Vec2{20, 105}}, {std::size_t{1}, Vec2{20, 305}}}) {
        CAPTURE(nth);
        f.session.frames.clear();
        click_card(f.session, f.input, f.camera, "t.row", rest, nth);
        REQUIRE(f.session.frames.size() == 2);
        CHECK(f.session.frames[0].clicked);
        CHECK(f.session.frames[0].mouse == centre);
        CHECK_FALSE(f.session.frames[1].clicked);
        CHECK(f.session.frames[1].mouse == rest);
    }
}

TEST_CASE("click_card fails on a card that is only in the world" * doctest::should_fail()) {
    Fixture f;
    f.session.show_in_world("t.creature");
    click_card(f.session, f.input, f.camera, "t.creature", rest);
}

TEST_CASE("toggle_debug_mode switches only debug mode, closes the settings and rests the pointer") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        Fixture f;
        f.camera.viewport = viewport;
        for (const bool on : {true, false}) {
            toggle_debug_mode(f.session, f.input, f.camera, rest);
            CHECK(f.session.debug == on);
            CHECK_FALSE(f.session.statistics);
            CHECK_FALSE(f.session.frame_times);
            CHECK_FALSE(f.session.settings.visible());
            REQUIRE_FALSE(f.session.frames.empty());
            CHECK(f.session.frames.back().mouse == rest);
        }
    }
}

TEST_CASE("toggle_debug_mode finds its row below VIEW too, and leaves the view as it was") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        Fixture f(true);
        f.camera.viewport = viewport;
        for (const bool on : {true, false}) {
            toggle_debug_mode(f.session, f.input, f.camera, rest, true);
            CHECK(f.session.debug == on);
            CHECK(f.session.view.mode == kinetra::ViewMode::flat);
            CHECK_FALSE(f.session.statistics);
            CHECK_FALSE(f.session.frame_times);
            CHECK_FALSE(f.session.settings.visible());
            REQUIRE_FALSE(f.session.frames.empty());
            CHECK(f.session.frames.back().mouse == rest);
        }
    }
}
