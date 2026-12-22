#include "kinetra_lab/guide.h"
#include "kinetra_lab/sound.h"

#include <kinetra/runtime/sound.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using kinetra_lab::Guide;
using kinetra_lab::GuideMemory;

ui::CardCatalog test_cards() {
    std::vector<ui::ExplainCard> cards;
    for (const char *id : {"t.help", "t.world"})
        cards.push_back(
            {.id = id, .title = id, .what = "What it is.", .why = {}, .try_this = {}, .source = {}});
    return ui::CardCatalog{std::move(cards)};
}

struct Fixture {
    std::shared_ptr<GuideMemory> memory;
    Guide guide;
    kinetra::Camera2D camera{};

    explicit Fixture(std::shared_ptr<GuideMemory> given = std::make_shared<GuideMemory>())
        : memory(std::move(given)), guide(test_cards(), memory, "t.help") {}
    void frame(const kinetra::Input &input, bool panel = false, double elapsed = 1.0 / 60) {
        guide.frame(input, camera, elapsed, nullptr, panel,
                    [](ui::Frame &frame) { frame.explain({{400, 300}, {40, 40}}, "t.world"); });
    }
    bool shows(std::string_view card) const {
        for (const auto &entry : guide.explained().entries())
            if (entry.card == card)
                return true;
        return false;
    }
};

kinetra::Input click_at(kinetra::Vec2 point, bool right = false, float notches = 0) {
    kinetra::SyntheticInput input;
    input.move_to(point).press_button(kinetra::MouseButton::left);
    if (right)
        input.press_button(kinetra::MouseButton::right);
    if (notches != 0)
        input.scroll(notches);
    return input.next_frame();
}
}

TEST_CASE("a press on the `?` button is the guide's, elsewhere the world's") {
    Fixture fixture;
    CHECK_FALSE(fixture.guide.world_input(click_at(Guide::help_rect().center())).clicked);
    CHECK(fixture.guide.world_input(click_at({600, 400})).clicked);
    const auto wheel = click_at(Guide::help_rect().center(), false, 1);
    CHECK(fixture.guide.world_input(wheel).wheel == 1);
}

TEST_CASE("a tap on the `?` button is the guide's, elsewhere the world's") {
    Fixture fixture;
    const auto tapped = [&](kinetra::Vec2 at) {
        kinetra::SyntheticInput input;
        input.move_to({600, 400}).next_frame();
        const auto actions =
            kinetra_lab::actions(fixture.guide.world_input(input.touch_tap(1, at).next_frame()));
        return actions.point.started;
    };
    CHECK_FALSE(tapped(Guide::help_rect().center()));
    CHECK(tapped({600, 400}));
}

TEST_CASE("on a dense screen the `?` button's touch target and tap slop grow with the density") {
    Fixture fixture;
    const auto edge = [](float density) {
        const kinetra::Vec2 help = Guide::help_rect().center();
        float gap = 0;
        while (gap < 400 &&
               Guide::on_help({help.x, Guide::help_rect().bottom() + gap}, kinetra::Device::touch, density))
            gap += 1;
        return kinetra::Vec2{help.x, Guide::help_rect().bottom() + gap};
    };
    const auto kept = [&](kinetra::Vec2 from, kinetra::Vec2 to, float density) {
        kinetra::SyntheticInput finger;
        finger.touch_down(1, from);
        if (from.y != to.y)
            finger.touch_move(1, to);
        kinetra::Input input = finger.next_frame();
        input.density = density;
        return fixture.guide.world_input(input).fingers.size();
    };
    const kinetra::Vec2 beside = edge(1);
    REQUIRE(Guide::on_help(beside, kinetra::Device::touch, 2));
    CHECK(kept(beside, beside, 1) == 1);
    CHECK(kept(beside, beside, 2) == 0);
    const kinetra::Vec2 outside = edge(2);
    const kinetra::Vec2 drifted = outside - kinetra::Vec2{0, 20};
    REQUIRE(Guide::on_help(drifted, kinetra::Device::touch, 2));
    CHECK(kept(outside, drifted, 1) == 1);
    CHECK(kept(outside, drifted, 2) == 0);
}

namespace {
std::optional<ui::Rect> card_beside_world(const std::vector<ui::Rect> &clear) {
    Fixture fixture;
    fixture.guide.keep_clear(clear);
    kinetra::SyntheticInput mouse;
    fixture.frame(mouse.move_to(Guide::help_rect().center()).click().next_frame());
    REQUIRE(fixture.guide.explaining());
    mouse.move_to({420, 320});
    for (int i = 0; i < 4; ++i)
        fixture.frame(mouse.next_frame(), false, 0.25);
    const ui::Rect world{{400, 300}, {40, 40}};
    for (const auto &entry : fixture.guide.explained().entries())
        if (entry.card == "t.world" && !(entry.rect == world))
            return entry.rect;
    return std::nullopt;
}
}

TEST_CASE("the guide's explain card keeps clear of the areas it was given, and without any stays put") {
    const auto plain = card_beside_world({});
    REQUIRE(plain);
    const auto beside = card_beside_world({ui::Rect{{0, 700}, {60, 60}}});
    REQUIRE(beside);
    CHECK(beside->left() == plain->left());
    CHECK(beside->top() == plain->top());
    const auto moved = card_beside_world({*plain});
    REQUIRE(moved);
    const float x = std::min(moved->right(), plain->right()) - std::max(moved->left(), plain->left());
    const float y = std::min(moved->bottom(), plain->bottom()) - std::max(moved->top(), plain->top());
    CHECK_FALSE((x >= 1 && y >= 1));
    CHECK(moved->left() >= 0);
    CHECK(moved->top() >= 0);
    CHECK(moved->right() <= 1280);
    CHECK(moved->bottom() <= 800);
}

TEST_CASE("the drawn frame keeps a finger that is still down, at its place, without starting it again") {
    Fixture fixture;
    kinetra::SyntheticInput finger;
    fixture.guide.remember_shown(finger.touch_down(1, {420, 320}).touch_tap(2, {600, 400}).next_frame());
    const auto &fingers = fixture.guide.shown_input().fingers;
    REQUIRE(fingers.size() == 1);
    CHECK(fingers[0].id == 1);
    CHECK(fingers[0].position.x == 420);
    CHECK(fingers[0].position.y == 320);
    CHECK_FALSE(fingers[0].started);
    CHECK(fingers[0].down);
}

TEST_CASE("on a phone a drifting tap beside the `?` button turns explain mode on and stays from the world "
          "(#1131)") {
    Fixture fixture;
    fixture.camera.viewport = {412, 915};
    const kinetra::Vec2 help = Guide::help_rect().center();
    const kinetra::Vec2 below{help.x, Guide::help_rect().bottom() + 10};
    CHECK_FALSE(Guide::help_rect().contains(below));
    kinetra::SyntheticInput finger;
    finger.touch_down(1, below);
    const kinetra::Input pressed = finger.next_frame();
    fixture.frame(pressed);
    CHECK(fixture.guide.world_input(pressed).fingers.empty());
    finger.touch_move(1, below + kinetra::Vec2{6, -4}).touch_up(1);
    const kinetra::Input lifted = finger.next_frame();
    CHECK_FALSE(kinetra_lab::actions(fixture.guide.world_input(lifted)).point.started);
    fixture.frame(lifted);
    CHECK_MESSAGE(fixture.guide.explaining(), "a tap 10 px below `?` with a small drift missed it");

    const kinetra::Vec2 below_settings{30, Guide::help_rect().bottom() + 10};
    finger.touch_tap(2, below_settings);
    const kinetra::Input settings_tap = finger.next_frame();
    fixture.frame(settings_tap);
    CHECK_MESSAGE(fixture.guide.explaining(), "a tap meant for SETTINGS also turned `?`");
    CHECK(kinetra_lab::actions(fixture.guide.world_input(settings_tap)).point.started);

    fixture.frame(click_at(below));
    CHECK_MESSAGE(fixture.guide.explaining(), "a mouse click keeps to the drawn `?`");
    CHECK(fixture.guide.world_input(click_at(below)).clicked);
}

namespace {
struct Swipe {
    bool explaining;
    bool world_pointed;
    bool world_saw_finger;
};

Swipe swipe(kinetra::Vec2 from, kinetra::Vec2 to) {
    Fixture fixture;
    fixture.camera.viewport = {412, 915};
    kinetra::SyntheticInput finger;
    Swipe seen{false, false, false};
    const auto step = [&](const kinetra::Input &input) {
        fixture.frame(input);
        const kinetra::Input world = fixture.guide.world_input(input);
        seen.world_pointed = seen.world_pointed || kinetra_lab::actions(world).point.started;
        seen.world_saw_finger = seen.world_saw_finger || !world.fingers.empty();
    };
    step(finger.touch_down(1, from).next_frame());
    step(finger.touch_move(1, to).next_frame());
    step(finger.touch_up(1).next_frame());
    seen.explaining = fixture.guide.explaining();
    return seen;
}
}

TEST_CASE("on a phone a tap that lands on the `?` button after a drift from below turns explain mode on "
          "and never reaches the world (#1131)") {
    const kinetra::Vec2 help = Guide::help_rect().center();
    const Swipe seen = swipe({help.x, 40}, {help.x, 30});
    CHECK_MESSAGE(seen.explaining, "the tap was lifted on the `?` target");
    CHECK_FALSE_MESSAGE(seen.world_pointed, "the world also took the tap the `?` button answered");
}

TEST_CASE(
    "on a phone a tap that drifts off the `?` button and lands on the world is the world's tap (#1131)") {
    const kinetra::Vec2 help = Guide::help_rect().center();
    const Swipe seen = swipe({help.x, 30}, {help.x, 40});
    CHECK_FALSE_MESSAGE(seen.explaining, "the tap was lifted off the `?` target");
    CHECK_MESSAGE(seen.world_pointed, "a tap lifted on the world reached neither the guide nor the world");
}

TEST_CASE("on a phone a finger on the `?` button may drift 13 px and still turn explain mode on (#1131)") {
    const kinetra::Vec2 help = Guide::help_rect().center();
    const Swipe seen = swipe(help, help + kinetra::Vec2{0, 13});
    CHECK(seen.explaining);
    CHECK_FALSE(seen.world_pointed);
    CHECK_FALSE(seen.world_saw_finger);
}

TEST_CASE("on a phone a finger that starts on the `?` button and drifts past the tap slop is no tap and no "
          "world drag") {
    const kinetra::Vec2 help = Guide::help_rect().center();
    const Swipe seen = swipe(help, help + kinetra::Vec2{0, 16});
    CHECK_FALSE(seen.explaining);
    CHECK_FALSE(seen.world_pointed);
    CHECK_FALSE(seen.world_saw_finger);
}

TEST_CASE("the `?` button turns explain mode on, and the frame registers the screen and the button") {
    Fixture fixture;
    fixture.frame({});
    CHECK_FALSE(fixture.guide.explaining());
    CHECK(fixture.shows("t.world"));
    CHECK(fixture.shows("t.help"));
    CHECK(ui::unexplained(fixture.guide.explained(), fixture.guide.cards()).empty());
    fixture.frame(click_at(Guide::help_rect().center()));
    CHECK(fixture.guide.explaining());
    fixture.frame(click_at(Guide::help_rect().center()));
    CHECK_FALSE(fixture.guide.explaining());
}

TEST_CASE("the guide shows no tour and no hint strip, and a press anywhere but `?` is the world's (#938)") {
    Fixture fixture;
    for (int i = 0; i < 3; ++i)
        fixture.frame({});
    CHECK(fixture.guide.explained().entries().size() == 2);
    CHECK_FALSE(fixture.guide.explaining());
    CHECK(fixture.guide.shown() == std::nullopt);
    CHECK(fixture.guide.world_input(click_at({60, fixture.camera.viewport.y - 45})).clicked);
}

TEST_CASE("the `?` button hides with the toolbar while the settings panel is open (#936)") {
    Fixture fixture;
    fixture.frame({}, true);
    CHECK_FALSE(fixture.shows("t.help"));
    fixture.frame(click_at(Guide::help_rect().center()), true);
    CHECK_FALSE(fixture.guide.explaining());
    CHECK(fixture.guide.world_input(click_at(Guide::help_rect().center()), true).clicked);
    fixture.frame({});
    CHECK(fixture.shows("t.help"));
}

TEST_CASE("the shown input keeps held buttons and drops presses") {
    Fixture fixture;
    const auto input = click_at({10, 20}, true);
    fixture.guide.remember_shown(input);
    const auto &shown = fixture.guide.shown_input();
    CHECK(shown.mouse == kinetra::Vec2{10, 20});
    CHECK_FALSE(shown.clicked);
    CHECK_FALSE(shown.right_clicked);
    CHECK(shown.mouse_down);
    CHECK(shown.right_mouse_down);
}

TEST_CASE("the guide's device is the latest event's, a pointer move included") {
    Fixture fixture;
    CHECK(fixture.guide.device() == kinetra::Device::none);
    kinetra::SyntheticInput input;
    input.move_to({100, 100});
    fixture.frame(input.next_frame());
    input.tap(kinetra::Key::d);
    fixture.frame(input.next_frame());
    CHECK(fixture.guide.device() == kinetra::Device::keyboard);
    fixture.frame(input.next_frame());
    CHECK_MESSAGE(fixture.guide.device() == kinetra::Device::keyboard, "a still frame keeps the device");
    input.move_to({120, 100});
    fixture.frame(input.next_frame());
    CHECK(fixture.guide.device() == kinetra::Device::mouse);
}

TEST_CASE("a live card replaces its catalog card for the element under the pointer, that frame only") {
    Fixture fixture;
    fixture.frame(click_at(Guide::help_rect().center()));
    REQUIRE(fixture.guide.explaining());
    kinetra::SyntheticInput input;
    input.move_to({420, 320});
    std::size_t asked = 0;
    const Guide::LiveCard live = [&](std::size_t index, const ui::ExplainEntry &entry) {
        ++asked;
        auto card = *fixture.guide.cards().find(entry.card);
        card.what = "Live " + std::to_string(index) + ".";
        return std::optional{card};
    };
    for (int frame = 0; frame < 40; ++frame)
        fixture.guide.frame(
            input.next_frame(), fixture.camera, 1.0 / 60, nullptr, false,
            [](ui::Frame &screen) { screen.explain({{400, 300}, {40, 40}}, "t.world"); }, live);
    CHECK(asked == 40);
    REQUIRE(fixture.guide.shown());
    CHECK(fixture.guide.shown()->id == "t.world");
    CHECK(fixture.guide.shown()->what == "Live 0.");
    fixture.frame(input.next_frame());
    REQUIRE(fixture.guide.shown());
    CHECK(fixture.guide.shown()->what == "What it is.");
}

TEST_CASE("a live card is looked up where a finger touches, as the kit's explain mode looks") {
    Fixture fixture;
    fixture.frame(click_at(Guide::help_rect().center()));
    kinetra::SyntheticInput input;
    input.move_to({100, 100}).touch_down(1, {420, 320});
    std::size_t asked = 0;
    const Guide::LiveCard live = [&](std::size_t, const ui::ExplainEntry &entry) {
        ++asked;
        auto card = *fixture.guide.cards().find(entry.card);
        card.what = "Touched.";
        return std::optional{card};
    };
    for (int frame = 0; frame < 40; ++frame)
        fixture.guide.frame(
            input.next_frame(), fixture.camera, 1.0 / 60, nullptr, false,
            [](ui::Frame &screen) { screen.explain({{400, 300}, {40, 40}}, "t.world"); }, live);
    CHECK(asked == 40);
    REQUIRE(fixture.guide.shown());
    CHECK(fixture.guide.shown()->what == "Touched.");
}

TEST_CASE("a guide memory holds the run's accessibility, and a session without one gets its own") {
    const auto memory = std::make_shared<GuideMemory>();
    REQUIRE(memory->accessibility);
    CHECK_FALSE(memory->accessibility->calm);
    CHECK(kinetra_lab::accessibility_of(memory) == memory->accessibility);
    const auto alone = kinetra_lab::accessibility_of(nullptr);
    REQUIRE(alone);
    CHECK(alone != memory->accessibility);
}

TEST_CASE("MY DATA's rows of a memory: none without a memory or rows, and asked anew for each panel") {
    CHECK(kinetra_lab::data_rows_of(nullptr).empty());
    const auto memory = std::make_shared<GuideMemory>();
    CHECK(kinetra_lab::data_rows_of(memory).empty());
    int asked = 0;
    memory->data_rows = [&asked] {
        ++asked;
        return std::vector<kinetra::ActionRow>{{"EXPORT", [] {}}, {"IMPORT", [] {}}};
    };
    const auto rows = kinetra_lab::data_rows_of(memory);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].label == "EXPORT");
    CHECK(rows[1].label == "IMPORT");
    CHECK(asked == 1);
    (void)kinetra_lab::data_rows_of(memory);
    CHECK(asked == 2);
}

TEST_CASE(
    "MY DATA's rows are asked again when the settings panel opens, and renew it only when a text changed "
    "(#475)") {
    const auto memory = std::make_shared<GuideMemory>();
    std::string info = "MAY CLEAR";
    int asked = 0;
    memory->data_rows = [&] {
        ++asked;
        return std::vector<kinetra::ActionRow>{{"THIS BROWSER", [] {}, info}};
    };
    kinetra_lab::DataRows data(memory);
    CHECK(asked == 1);
    const auto panel = [&data] { return kinetra::SettingsOverlay({data.rows().begin(), data.rows().end()}); };
    auto settings = panel();
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    kinetra::SyntheticInput input;
    const auto frame = [&](const kinetra::Input &now) {
        const bool renewed = data.renewed(settings, now);
        if (renewed)
            settings = panel();
        settings.update(now, camera);
        return renewed;
    };
    CHECK_FALSE(frame(input.move_to({600, 400}).next_frame()));
    CHECK_FALSE(frame(input.click().next_frame()));
    CHECK(asked == 1);

    info = "KEEPS IT";
    CHECK(frame(input.press(kinetra::Key::control).next_frame()));
    CHECK(asked == 2);
    CHECK_FALSE(settings.visible());
    CHECK_FALSE(frame(input.release(kinetra::Key::control).next_frame()));
    CHECK_MESSAGE(settings.visible(), "a renewed panel still opens when CTRL is let go");
    CHECK(settings.info_lines(0) == std::vector<std::string>{"KEEPS IT"});

    info = "KEEPS MORE";
    CHECK_FALSE(frame(input.press(kinetra::Key::control).next_frame()));
    CHECK_FALSE(frame(input.release(kinetra::Key::control).next_frame()));
    CHECK_FALSE(settings.visible());
    CHECK_MESSAGE(asked == 2, "an open panel is not renewed under the pointer");

    CHECK(frame(input.move_to({10, 10}).click().next_frame()));
    CHECK_MESSAGE(settings.visible(), "a renewed panel opens with the tap that renewed it");
    CHECK(settings.info_lines(0) == std::vector<std::string>{"KEEPS MORE"});
    frame(input.tap(kinetra::Key::control).next_frame());
    frame(input.next_frame());
    REQUIRE_FALSE(settings.visible());
    CHECK_FALSE(frame(input.move_to({10, 10}).click().next_frame()));
    CHECK(settings.visible());
    CHECK(asked == 4);
}

TEST_CASE("holding CTRL asks MY DATA's rows once, not on every frame (#475)") {
    const auto memory = std::make_shared<GuideMemory>();
    int asked = 0;
    memory->data_rows = [&asked] {
        return std::vector<kinetra::ActionRow>{{"THIS BROWSER", [] {}, std::to_string(++asked)}};
    };
    kinetra_lab::DataRows data(memory);
    REQUIRE(asked == 1);
    const kinetra::SettingsOverlay settings({});
    kinetra::SyntheticInput input;
    CHECK(data.renewed(settings, input.press(kinetra::Key::control).next_frame()));
    for (int frame = 0; frame < 30; ++frame)
        CHECK_FALSE(data.renewed(settings, input.next_frame()));
    CHECK_FALSE(data.renewed(settings, input.release(kinetra::Key::control).next_frame()));
    CHECK(asked == 2);
    CHECK(data.rows().at(0).info == "2");
}

TEST_CASE("a tap just below SETTINGS asks MY DATA's rows while a key goes down (Kinetra#731)") {
    const auto memory = std::make_shared<GuideMemory>();
    int asked = 0;
    memory->data_rows = [&asked] {
        return std::vector<kinetra::ActionRow>{{"THIS BROWSER", [] {}, std::to_string(++asked)}};
    };
    for (const bool key : {false, true}) {
        CAPTURE(key);
        kinetra_lab::DataRows data(memory);
        kinetra::SettingsOverlay settings({});
        kinetra::Camera2D camera;
        camera.viewport = {390, 844};
        kinetra::SyntheticInput input;
        if (key)
            input.press(kinetra::Key::d);
        const auto now = input.touch_tap(1, {10, kinetra::SettingsOverlay::toolbar_height + 4}).next_frame();
        CHECK(data.renewed(settings, now));
        settings.update(now, camera);
        CHECK(settings.visible());
    }
}

TEST_CASE("a panel without MY DATA's rows is never renewed") {
    kinetra_lab::DataRows none(nullptr);
    CHECK(none.rows().empty());
    const kinetra::SettingsOverlay settings({});
    kinetra::SyntheticInput input;
    CHECK_FALSE(none.renewed(settings, input.press(kinetra::Key::control).next_frame()));
}

TEST_CASE("a guide memory holds the run's sound, on at volume 0.3, and a session without one gets its own") {
    const auto memory = std::make_shared<GuideMemory>();
    REQUIRE(memory->sound);
    CHECK(memory->sound->on);
    CHECK(memory->sound->volume == doctest::Approx(0.3f));
    CHECK(kinetra_lab::sound_of(memory) == memory->sound);
    const auto alone = kinetra_lab::sound_of(nullptr);
    REQUIRE(alone);
    CHECK(alone != memory->sound);
    CHECK(alone->on);
}

TEST_CASE(
    "a guide memory holds a MemoryStore unless given the run's, and a session without one gets its own") {
    const auto memory = std::make_shared<GuideMemory>();
    REQUIRE(memory->store);
    CHECK(dynamic_cast<kinetra_lab::MemoryStore *>(memory->store.get()) != nullptr);
    CHECK(kinetra_lab::store_of(memory) == memory->store);
    const auto alone = kinetra_lab::store_of(nullptr);
    REQUIRE(alone);
    CHECK(alone != memory->store);
    CHECK(dynamic_cast<kinetra_lab::MemoryStore *>(alone.get()) != nullptr);

    const std::shared_ptr<kinetra_lab::Store> run = std::make_shared<kinetra_lab::MemoryStore>();
    const auto given = kinetra_lab::guide_memory(run, "demo");
    CHECK(given->store == run);
    CHECK(given->lab == "demo");
    REQUIRE(given->settings);
    CHECK(given->settings->store() == run);
    const auto without = kinetra_lab::guide_memory(nullptr, "demo");
    REQUIRE(without->store);
    CHECK(dynamic_cast<kinetra_lab::MemoryStore *>(without->store.get()) != nullptr);
}

TEST_CASE("the run's settings start from the settings file, and every lab's memory shares them") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    kinetra_lab::Settings file{.calm = true, .sound_on = false, .volume = 0.5f};
    REQUIRE(kinetra_lab::save_settings(*store, file));

    const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
    CHECK(settings->status() == kinetra_lab::Document::Read::read);
    CHECK(settings->accessibility()->calm);
    CHECK_FALSE(settings->sound()->on);
    CHECK(settings->sound()->volume == doctest::Approx(0.5));
    const auto demo = kinetra_lab::lab_memory(settings, "demo");
    const auto dotio = kinetra_lab::lab_memory(settings, "dotio");
    CHECK(demo->accessibility == settings->accessibility());
    CHECK(dotio->accessibility == settings->accessibility());
    CHECK(demo->sound == dotio->sound);
    CHECK(demo->store == store);

    const kinetra_lab::RunSettings fresh(std::make_shared<kinetra_lab::MemoryStore>());
    CHECK(fresh.status() == kinetra_lab::Document::Read::fresh);
    CHECK_FALSE(fresh.accessibility()->calm);
    CHECK(fresh.sound()->on);
    CHECK(fresh.sound()->volume == doctest::Approx(kinetra::SoundSettings{}.volume));
}

TEST_CASE("a run's sound keeps Kinetra's UI-sound default, with or without a settings file") {
    const kinetra_lab::RunSettings fresh(std::make_shared<kinetra_lab::MemoryStore>());
    CHECK(fresh.sound()->ui == kinetra::SoundSettings{}.ui);
    CHECK(fresh.sound()->ui);

    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    {
        kinetra_lab::RunSettings first(store);
        first.sound()->on = false;
        first.sound()->volume = 0.7f;
        first.keep();
    }
    const kinetra_lab::RunSettings loaded(store);
    REQUIRE_FALSE(loaded.sound()->on);
    CHECK(loaded.sound()->volume == doctest::Approx(0.7f));
    CHECK_MESSAGE(loaded.sound()->ui, "a saved SOUND row leaves the UI sounds at Kinetra's default");
}

TEST_CASE("the guide writes the settings file once per change: CALM MODE and SOUND") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
    Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
    kinetra::SyntheticInput input;
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 0);
    CHECK_FALSE(store->read(kinetra_lab::settings_entry));

    settings->accessibility()->calm = true;
    fixture.frame(input.next_frame());
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 1);
    CHECK(kinetra_lab::RunSettings(store).accessibility()->calm);

    settings->sound()->on = false;
    fixture.frame(input.next_frame());
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 2);
    CHECK_FALSE(kinetra_lab::RunSettings(store).sound()->on);
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 2);
}

TEST_CASE("each lab starts in the view it was left in, and a view chosen in one lab stays there") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    {
        const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
        const auto demo = kinetra_lab::lab_memory(settings, "demo");
        CHECK(demo->view == kinetra::SceneView{});
        Fixture fixture(demo);
        kinetra::SyntheticInput input;
        fixture.frame(input.next_frame());
        CHECK_FALSE(store->read(kinetra_lab::settings_entry));
        kinetra_lab::chosen_view_of(demo)->mode = kinetra::ViewMode::perspective;
        fixture.frame(input.next_frame());
        fixture.frame(input.next_frame());
        CHECK(settings->writes() == 1);
        CHECK(kinetra_lab::lab_memory(settings, "dotio")->view == kinetra::SceneView{});
        CHECK(kinetra_lab::lab_memory(settings, "demo")->view == kinetra::perspective_view);
    }
    const auto restarted = std::make_shared<kinetra_lab::RunSettings>(store);
    CHECK(kinetra_lab::lab_memory(restarted, "demo")->view == kinetra::perspective_view);
    CHECK(kinetra_lab::lab_memory(restarted, "dotio")->view == kinetra::SceneView{});
    CHECK(kinetra_lab::preview_memory(kinetra_lab::lab_memory(restarted, "demo"))->view ==
          kinetra::SceneView{});

    restarted->accessibility()->calm = true;
    CHECK(restarted->keep());
    CHECK(kinetra_lab::lab_memory(std::make_shared<kinetra_lab::RunSettings>(store), "demo")->view ==
          kinetra::perspective_view);
}

TEST_CASE("a chosen view tips over in small steps, also with the panel open, and calm mode jumps") {
    kinetra::SyntheticInput input;
    for (const bool panel : {false, true}) {
        CAPTURE(panel);
        Fixture fixture;
        fixture.frame(input.next_frame(), panel);
        fixture.memory->chosen_view->mode = kinetra::ViewMode::angled;
        float tilt = 0;
        int steps = 0;
        while (fixture.guide.view() != kinetra::angled_view && steps < 100) {
            fixture.frame(input.next_frame(), panel);
            CHECK(fixture.guide.view().tilt > tilt);
            CHECK(fixture.guide.view().tilt - tilt < kinetra::angled_view.tilt / 10);
            tilt = fixture.guide.view().tilt;
            ++steps;
        }
        CHECK(steps >= 24);
        CHECK(steps <= 25);

        fixture.memory->chosen_view->mode = kinetra::ViewMode::flat;
        for (int frame = 0; frame < 12; ++frame)
            fixture.frame(input.next_frame(), panel);
        const float halfway = fixture.guide.view().tilt;
        fixture.memory->chosen_view->mode = kinetra::ViewMode::angled;
        fixture.frame(input.next_frame(), panel);
        CHECK(std::abs(fixture.guide.view().tilt - halfway) < kinetra::angled_view.tilt / 10);
    }
    Fixture calm;
    calm.memory->accessibility->calm = true;
    calm.memory->chosen_view->mode = kinetra::ViewMode::perspective;
    calm.frame(input.next_frame());
    CHECK(calm.guide.view() == kinetra::perspective_view);
}

TEST_CASE("a view set from outside stays until a view is chosen") {
    Fixture fixture;
    kinetra::SyntheticInput input;
    fixture.memory->view = kinetra::perspective_view;
    for (int frame = 0; frame < 5; ++frame)
        fixture.frame(input.next_frame());
    CHECK(fixture.guide.view() == kinetra::perspective_view);
}

TEST_CASE("the settled view is the one a switch ends in, from the choice on, and else the one that is on") {
    Fixture fixture;
    kinetra::SyntheticInput input;
    CHECK(fixture.guide.settled_view() == kinetra::SceneView{});
    fixture.memory->view = kinetra::angled_view;
    CHECK(fixture.guide.settled_view() == kinetra::angled_view);
    const std::array<kinetra::SceneView, 3> ends{kinetra::perspective_view, kinetra::SceneView{},
                                                 kinetra::angled_view};
    for (const auto &wanted : ends) {
        fixture.memory->chosen_view->mode = wanted.mode;
        for (int frame = 0; frame < 30; ++frame) {
            CHECK(fixture.guide.settled_view() == wanted);
            fixture.frame(input.next_frame());
        }
        CHECK(fixture.guide.view() == wanted);
    }
}

TEST_CASE("TAB goes round the views where no settings panel listens") {
    Fixture fixture;
    kinetra::SyntheticInput input;
    for (const auto wanted :
         {kinetra::ViewMode::angled, kinetra::ViewMode::perspective, kinetra::ViewMode::flat}) {
        fixture.guide.take_next_view_key(input.tap(kinetra::Key::tab).next_frame());
        CHECK(fixture.memory->chosen_view->mode == wanted);
        fixture.guide.take_next_view_key(input.next_frame());
        CHECK(fixture.memory->chosen_view->mode == wanted);
    }
}

TEST_CASE("an earlier build's settings file with each lab's tour and hints reads, and the next write drops "
          "them (#938)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const std::string old =
        R"({"format":"kinetra-lab.settings","version":1,"data":{"calm_mode":true,"sound":{"on":false,)"
        R"("volume":0.5},"guides":{"demo":{"tour_seen":true,"hints_gone":["drag"]}}}})";
    REQUIRE(store->write(kinetra_lab::settings_entry, old));
    const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
    CHECK(settings->status() == kinetra_lab::Document::Read::read);
    CHECK(settings->accessibility()->calm);
    CHECK_FALSE(settings->sound()->on);
    CHECK(settings->sound()->volume == doctest::Approx(0.5));

    Fixture fixture(kinetra_lab::lab_memory(settings, "demo"));
    kinetra::SyntheticInput input;
    fixture.frame(input.next_frame());
    CHECK_MESSAGE(settings->writes() == 0, "an old file is not rewritten for its guides alone");
    settings->accessibility()->calm = false;
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 1);
    const auto written = store->read(kinetra_lab::settings_entry);
    REQUIRE(written);
    const auto data = nlohmann::json::parse(*written);
    CHECK(data.at("version") == 1);
    CHECK_FALSE(data.at("data").contains("guides"));
    CHECK_FALSE(kinetra_lab::RunSettings(store).accessibility()->calm);
}

TEST_CASE("a setting left out of the run's set is neither taken from the file nor written") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    kinetra_lab::Settings file{.calm = true, .sound_on = false, .volume = 0.5f};
    REQUIRE(kinetra_lab::save_settings(*store, file));
    using kinetra_lab::SavedSetting;
    const auto run = [&store](SavedSetting left_out) {
        return std::make_shared<kinetra_lab::RunSettings>(store,
                                                          kinetra_lab::saved_settings.without(left_out));
    };
    kinetra::SyntheticInput input;

    SUBCASE("calm mode") {
        const auto settings = run(SavedSetting::calm_mode);
        CHECK_FALSE(settings->accessibility()->calm);
        Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
        settings->accessibility()->calm = true;
        fixture.frame(input.next_frame());
        CHECK(settings->writes() == 0);
    }
    SUBCASE("sound") {
        const auto settings = run(SavedSetting::sound);
        CHECK(settings->sound()->on);
        Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
        settings->sound()->on = false;
        fixture.frame(input.next_frame());
        CHECK(settings->writes() == 0);
    }
}

TEST_CASE("a newer build's settings file is kept, and a refused write is not tried again") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const std::string newer = R"({"format":"kinetra-lab.settings","version":2,"data":{}})";
    REQUIRE(store->write(kinetra_lab::settings_entry, newer));
    const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
    CHECK(settings->status() == kinetra_lab::Document::Read::newer);
    Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
    settings->accessibility()->calm = true;
    CHECK_FALSE(settings->keep());
    CHECK_FALSE(settings->keep());
    CHECK(settings->writes() == 0);
    CHECK(store->read(kinetra_lab::settings_entry) == newer);
}

TEST_CASE("a memory without run settings writes nothing") {
    Fixture fixture;
    kinetra::SyntheticInput input;
    fixture.memory->accessibility->calm = true;
    fixture.frame(input.next_frame());
    CHECK(fixture.memory->store->entries().empty());
}

namespace {
bool same_effect(const kinetra::SoundEffect &a, const kinetra::SoundEffect &b) {
    if (a.count != b.count)
        return false;
    for (std::size_t i = 0; i < a.count; ++i) {
        const kinetra::Tone &x = a.tones[i];
        const kinetra::Tone &y = b.tones[i];
        if (x.wave != y.wave || x.start_hz != y.start_hz || x.end_hz != y.end_hz || x.delay != y.delay ||
            x.attack != y.attack || x.hold != y.hold || x.release != y.release || x.volume != y.volume ||
            x.duty != y.duty || x.decay != y.decay || x.filter != y.filter || x.cutoff_hz != y.cutoff_hz ||
            x.resonance != y.resonance)
            return false;
    }
    return true;
}
}

TEST_CASE("a lab's interface click is the UI kit's felt click, not the palette's chiptune click") {
    const auto settings =
        std::make_shared<kinetra_lab::RunSettings>(std::make_shared<kinetra_lab::MemoryStore>());
    kinetra_lab::SoundCues cues(kinetra_lab::lab_memory(settings, "demo")->sound);
    cues.click_if(true);
    REQUIRE(cues.pending().size() == 1);
    CHECK(same_effect(cues.pending()[0].effect, kinetra::sounds::ui::click()));
    CHECK_FALSE(same_effect(cues.pending()[0].effect, kinetra::sounds::click()));
    CHECK(cues.pending()[0].gain == 1.0f);
}

TEST_CASE("UI sounds are on in a run whose settings file was saved, with sound off or on") {
    for (const bool sound_on : {false, true}) {
        CAPTURE(sound_on);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        REQUIRE(kinetra_lab::save_settings(
            *store, kinetra_lab::Settings{.calm = true, .sound_on = sound_on, .volume = 0.5f}));
        const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
        REQUIRE(settings->status() == kinetra_lab::Document::Read::read);
        CHECK(settings->sound()->ui);
        const auto dotio = kinetra_lab::lab_memory(settings, "dotio");
        CHECK(dotio->sound->ui);
        kinetra_lab::SoundCues cues(dotio->sound);
        cues.click_if(true);
        CHECK(cues.pending().size() == 1);
    }
    CHECK(GuideMemory{}.sound->ui);
    CHECK(kinetra_lab::RunSettings(std::make_shared<kinetra_lab::MemoryStore>()).sound()->ui);
}

TEST_CASE("switching UI sounds off in one lab's run silences the interface click of every lab") {
    const auto settings =
        std::make_shared<kinetra_lab::RunSettings>(std::make_shared<kinetra_lab::MemoryStore>());
    kinetra_lab::SoundCues demo(kinetra_lab::lab_memory(settings, "demo")->sound);
    kinetra_lab::SoundCues evo(kinetra_lab::lab_memory(settings, "evo")->sound);
    demo.settings().ui = false;
    demo.click_if(true);
    evo.click_if(true);
    CHECK(demo.pending().empty());
    CHECK(evo.pending().empty());
    evo.play(kinetra::sounds::hit());
    evo.settings().ui = true;
    demo.click_if(true);
    CHECK(evo.pending().size() == 1);
    CHECK(demo.pending().size() == 1);
}

TEST_CASE(
    "on a phone a world drag that crosses the `?` button stays the world's drag and never turns explain "
    "mode on (#1131)") {
    Fixture fixture;
    fixture.camera.viewport = {412, 915};
    const kinetra::Vec2 help = Guide::help_rect().center();
    kinetra::SyntheticInput finger;
    bool always_seen = true;
    bool panned = false;
    const auto step = [&](const kinetra::Input &input) {
        fixture.frame(input);
        const kinetra::Input world = fixture.guide.world_input(input);
        always_seen = always_seen && world.fingers.size() == 1;
        panned = panned || kinetra_lab::actions(world).panning;
    };
    step(finger.touch_down(1, {help.x, 200}).next_frame());
    step(finger.touch_move(1, {help.x, 100}).next_frame());
    step(finger.touch_move(1, help).next_frame());
    step(finger.touch_move(1, {help.x, 200}).next_frame());
    step(finger.touch_up(1).next_frame());
    CHECK(always_seen);
    CHECK(panned);
    CHECK_FALSE(fixture.guide.explaining());
}

namespace {
using kinetra::SettingsOverlay;

struct Toolbar {
    bool debug{};
    std::shared_ptr<kinetra_lab::GifPress> press = std::make_shared<kinetra_lab::GifPress>();
    kinetra_lab::GifToolbar gif{press};
    SettingsOverlay settings = gif.on(SettingsOverlay({}, &debug));
    kinetra::Camera2D camera{};

    kinetra::Input step(const kinetra::Input &input, ui::Rect neighbor = {}) {
        settings.update(input, camera);
        gif.follow(settings);
        return kinetra_lab::GifToolbar::left_for_game(settings, input, neighbor);
    }
};

const kinetra::Vec2 gif_center = SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
}

TEST_CASE("a click on the GIF button asks for one GIF, and the game sees no press (#498)") {
    Toolbar bar;
    const auto left = bar.step(click_at(gif_center));
    CHECK_FALSE(left.clicked);
    CHECK_FALSE(left.mouse_down);
    CHECK(left.mouse.x == doctest::Approx(gif_center.x));
    CHECK(bar.press->take());
    CHECK_FALSE(bar.press->take());
}

TEST_CASE("a press elsewhere is the game's and asks for no GIF (#498)") {
    Toolbar bar;
    CHECK(bar.step(click_at({600, 400})).clicked);
    CHECK_FALSE(bar.press->take());
}

TEST_CASE("a tap on the GIF button asks for one GIF, and the game sees no finger (#498)") {
    Toolbar bar;
    kinetra::SyntheticInput input;
    input.move_to({600, 400}).next_frame();
    CHECK(bar.step(input.touch_tap(1, gif_center).next_frame()).fingers.empty());
    CHECK(bar.press->take());
    CHECK(bar.step(input.touch_tap(2, {600, 400}).next_frame()).fingers.size() == 1);
    CHECK_FALSE(bar.press->take());
    INFO("a button of the lab right under the bar keeps its own fingers");
    const ui::Rect neighbor{{gif_center.x - 4, gif_center.y - 4}, {8, 8}};
    CHECK(bar.step(input.touch_tap(3, gif_center).next_frame(), neighbor).fingers.size() == 1);
}

TEST_CASE("without a press to report to the top bar has no GIF button, and its place is the game's (#498)") {
    const kinetra_lab::GifToolbar none(nullptr);
    CHECK(none.button() == kinetra::GifButton::hidden);
    bool debug = false;
    auto settings = none.on(SettingsOverlay({}, &debug));
    kinetra::Camera2D camera;
    const auto input = click_at(gif_center);
    settings.update(input, camera);
    none.follow(settings);
    CHECK(kinetra_lab::GifToolbar::left_for_game(settings, input).clicked);
}

TEST_CASE("only a window's guide memory has the GIF button, and a preview's has none (#498)") {
    CHECK_FALSE(kinetra_lab::gif_press_of(nullptr));
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    CHECK_FALSE(kinetra_lab::gif_press_of(kinetra_lab::guide_memory(store, "demo")));
    const auto window = kinetra_lab::window_guide_memory(store, "demo");
    CHECK(kinetra_lab::gif_press_of(window));
    CHECK_FALSE(kinetra_lab::gif_press_of(kinetra_lab::preview_memory(window)));
}

TEST_CASE("the `?` button and the GIF button share the bar without taking each other's tap (#498)") {
    auto memory = std::make_shared<GuideMemory>();
    memory->gif = std::make_shared<kinetra_lab::GifPress>();
    const Fixture fixture(memory);
    CHECK(fixture.guide.gif_button() == kinetra::GifButton::shown);
    const kinetra::Vec2 help = Guide::help_rect().center();
    const float edge = SettingsOverlay::gif_cell(kinetra::GifButton::shown).left();
    for (const float x : {help.x, edge - 2, edge + 2, gif_center.x}) {
        CAPTURE(x);
        const bool on_help =
            Guide::on_help({x, help.y}, kinetra::Device::touch, 1, kinetra::GifButton::shown);
        const bool on_gif =
            SettingsOverlay::toolbar_at({x, help.y}, kinetra::Device::touch, 1, kinetra::GifButton::shown) ==
            kinetra::ToolbarButton::gif;
        CHECK(on_help != on_gif);
        CHECK(on_help == (x < edge));
        kinetra::SyntheticInput input;
        input.move_to({600, 400}).next_frame();
        const auto left = fixture.guide.world_input(input.touch_tap(1, {x, help.y}).next_frame());
        CHECK(left.fingers.empty() == on_help);
    }
}

TEST_CASE("a mouse press belongs to the place where it began, on the GIF button or in the game (#498)") {
    const kinetra::Vec2 world{600, 400};
    Toolbar bar;
    kinetra::SyntheticInput input;
    CHECK(bar.step(input.move_to(world).press_button(kinetra::MouseButton::left).next_frame()).clicked);
    const auto over_button = bar.step(input.move_to(gif_center).next_frame());
    CHECK(over_button.mouse_down);
    CHECK_FALSE(bar.press->take());
    bar.step(input.release_button(kinetra::MouseButton::left).next_frame());
    CHECK_FALSE(bar.press->take());

    CHECK_FALSE(bar.step(input.press_button(kinetra::MouseButton::left).next_frame()).mouse_down);
    CHECK(bar.press->take());
    CHECK_FALSE(bar.step(input.move_to(world).next_frame()).mouse_down);
    CHECK_FALSE(bar.step(input.next_frame()).mouse_down);
    CHECK_FALSE(bar.press->take());
    bar.step(input.release_button(kinetra::MouseButton::left).next_frame());
    bar.step(input.next_frame());
    const auto next = bar.step(input.press_button(kinetra::MouseButton::left).next_frame());
    CHECK(next.clicked);
    CHECK(next.mouse_down);
    CHECK_FALSE(bar.press->take());
}

TEST_CASE("a finger belongs to the place where it began, on the GIF button or in the game (#498)") {
    const kinetra::Vec2 world{600, 400};
    Toolbar bar;
    kinetra::SyntheticInput input;
    bar.step(input.move_to(world).next_frame());
    CHECK(bar.step(input.touch_down(1, world).next_frame()).fingers.size() == 1);
    CHECK(bar.step(input.touch_move(1, gif_center).next_frame()).fingers.size() == 1);
    CHECK(bar.step(input.touch_up(1).next_frame()).fingers.size() == 1);
    CHECK_FALSE(bar.press->take());
    bar.step(input.next_frame());

    CHECK(bar.step(input.touch_down(2, gif_center).next_frame()).fingers.empty());
    CHECK(bar.step(input.touch_move(2, world).next_frame()).fingers.empty());
    CHECK(bar.step(input.touch_up(2).next_frame()).fingers.empty());
    CHECK_FALSE_MESSAGE(bar.press->take(), "a finger that slid off the button is no tap on it");
    bar.step(input.next_frame());
    CHECK(bar.step(input.touch_tap(3, world).next_frame()).fingers.size() == 1);
}
