// Window-free tests of the shared guide (kinetra_lab/guide.h): which input the world gets under
// the `?` button, the hint strip and the tour card, what the launcher's memory keeps across a
// run's sessions, the kit's frame order, and which device's words a hint shows. Demo's explain
// tests cover the guide inside a lab.
#include "kinetra_lab/guide.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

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

/// A catalog with a card for every id the tests register.
ui::CardCatalog test_cards() {
    std::vector<ui::ExplainCard> cards;
    for (const char *id : {"t.help", "t.hints", "t.world", "t.step.one", "t.step.two"})
        cards.push_back(
            {.id = id, .title = id, .what = "What it is.", .why = {}, .try_this = {}, .source = {}});
    return ui::CardCatalog{std::move(cards)};
}

/// A guide over the test catalog with two hints, each done when its flag is set.
struct Fixture {
    std::shared_ptr<GuideMemory> memory;
    bool first_done{}, second_done{};
    int entered_one{}, entered_two{};
    Guide guide;
    kinetra::Camera2D camera{};

    explicit Fixture(std::shared_ptr<GuideMemory> given = std::make_shared<GuideMemory>())
        : memory(std::move(given)), guide(test_cards(), memory, "t.help", "t.hints") {
        guide.set_hints({{.id = "first",
                          .keys_and_mouse = "Do the first",
                          .touch = {},
                          .done = [this] { return first_done; }},
                         {.id = "second", .keys_and_mouse = "Do the second", .touch = {}, .done = [this] {
                              return second_done;
                          }}});
        guide.set_steps({{.card = "t.step.one", .text = {}, .on_enter = [this] { ++entered_one; }},
                         {.card = "t.step.two", .text = {}, .on_enter = [this] { ++entered_two; }}});
    }
    /// One frame over `input` whose screen registers one widget with card t.world.
    void frame(const kinetra::Input &input, bool modal = false, double elapsed = 1.0 / 60,
               bool panel = false) {
        guide.frame(input, camera, elapsed, nullptr, modal, panel,
                    [](ui::Frame &frame) { frame.explain({{400, 300}, {40, 40}}, "t.world"); });
    }
    bool shows(std::string_view card) const {
        for (const auto &entry : guide.explained().entries())
            if (entry.card == card)
                return true;
        return false;
    }
};

/// A frame whose left button goes down at `point`: pressed and held. With `right`, the right
/// button too; `notches` turns the wheel.
kinetra::Input click_at(kinetra::Vec2 point, bool right = false, float notches = 0) {
    kinetra::SyntheticInput input;
    input.move_to(point).press_button(kinetra::MouseButton::left);
    if (right)
        input.press_button(kinetra::MouseButton::right);
    if (notches != 0)
        input.scroll(notches);
    return input.next_frame();
}
} // namespace

TEST_CASE("a press on the `?` button or on the current hint is the guide's, elsewhere the world's") {
    Fixture fixture;
    const auto viewport = fixture.camera.viewport;
    CHECK_FALSE(fixture.guide.world_input(click_at(Guide::help_rect().center()), viewport, false).clicked);
    CHECK_FALSE(
        fixture.guide.world_input(click_at(Guide::hint_rect(viewport).center()), viewport, false).clicked);
    // An open settings panel hides the strip, so the press there is the panel's.
    CHECK(fixture.guide.world_input(click_at(Guide::hint_rect(viewport).center()), viewport, true).clicked);
    CHECK(fixture.guide.world_input(click_at({600, 400}), viewport, false).clicked);
    // The wheel passes even over the button.
    const auto wheel = click_at(Guide::help_rect().center(), false, 1);
    CHECK(fixture.guide.world_input(wheel, viewport, false).wheel == 1);
}

TEST_CASE("a tap on the `?` button or on the current hint is the guide's, elsewhere the world's") {
    Fixture fixture;
    const auto viewport = fixture.camera.viewport;
    const auto tapped = [&](kinetra::Vec2 at, bool modal = false) {
        kinetra::SyntheticInput input;
        input.move_to({600, 400}).next_frame();
        const auto actions = kinetra_lab::actions(
            fixture.guide.world_input(input.touch_tap(1, at).next_frame(), viewport, modal));
        return actions.point.started;
    };
    CHECK_FALSE(tapped(Guide::help_rect().center()));
    CHECK_FALSE(tapped(Guide::hint_rect(viewport).center()));
    CHECK(tapped(Guide::hint_rect(viewport).center(), true));
    CHECK(tapped({600, 400}));
}

TEST_CASE("once every hint went, the strip's place belongs to the world again") {
    Fixture fixture;
    fixture.first_done = fixture.second_done = true;
    fixture.frame({});
    const auto viewport = fixture.camera.viewport;
    CHECK(fixture.guide.world_input(click_at(Guide::hint_rect(viewport).center()), viewport, false).clicked);
    CHECK(fixture.memory->hints.gone == std::vector<std::string>{"first", "second"});
}

TEST_CASE("the `?` button turns explain mode on, and the frame registers the screen, button and strip") {
    Fixture fixture;
    fixture.frame({});
    CHECK_FALSE(fixture.guide.explaining());
    CHECK(fixture.shows("t.world"));
    CHECK(fixture.shows("t.help"));
    CHECK(fixture.shows("t.hints"));
    CHECK(ui::unexplained(fixture.guide.explained(), fixture.guide.cards()).empty());
    fixture.frame(click_at(Guide::help_rect().center()));
    CHECK(fixture.guide.explaining());
    // A modal frame hides the strip.
    fixture.frame({}, true);
    CHECK_FALSE(fixture.shows("t.hints"));
    CHECK(fixture.shows("t.help"));
}

TEST_CASE("the `?` button hides with the toolbar while the settings panel is open (#936)") {
    Fixture fixture;
    fixture.frame({}, true, 1.0 / 60, true);
    CHECK_FALSE(fixture.shows("t.help"));
    // A click where the button was does nothing: the panel holds that place.
    fixture.frame(click_at(Guide::help_rect().center()), true, 1.0 / 60, true);
    CHECK_FALSE(fixture.guide.explaining());
    // Nor does the guide keep that place from the panel: the press passes on.
    const auto viewport = fixture.camera.viewport;
    CHECK(fixture.guide.world_input(click_at(Guide::help_rect().center()), viewport, true, true).clicked);
    // Closed again, the button is back.
    fixture.frame({});
    CHECK(fixture.shows("t.help"));
}

TEST_CASE("the tour starts by itself once per memory, wherever the application asks") {
    Fixture fixture;
    fixture.guide.start_tour_if_due(false);
    CHECK_FALSE(fixture.guide.touring());
    CHECK(fixture.memory->tour_due);
    fixture.guide.start_tour_if_due(true);
    CHECK(fixture.guide.touring());
    CHECK_FALSE(fixture.memory->tour_due);
    fixture.frame({});
    CHECK(fixture.entered_one == 1);
    CHECK(fixture.shows("t.step.one"));
    // The next session of the run, with the same memory, starts without the tour.
    Guide next{test_cards(), fixture.memory, "t.help", "t.hints"};
    next.start_tour_if_due(true);
    CHECK_FALSE(next.touring());
}

TEST_CASE("Skip ends the tour and the hints with it, for the whole run") {
    Fixture fixture;
    fixture.guide.start_tour_if_due(true);
    fixture.frame({});
    // The tour registers its buttons last, Skip after Next.
    const ui::ExplainEntry *skip = nullptr;
    for (const auto &entry : fixture.guide.explained().entries())
        if (!entry.world && entry.card == "t.step.one")
            skip = &entry;
    REQUIRE(skip != nullptr);
    const auto press = click_at(skip->rect.center());
    // The tour card keeps its press from the world (ui::beside_tour).
    CHECK_FALSE(fixture.guide.world_input(press, fixture.camera.viewport, false).clicked);
    fixture.frame(press);
    CHECK_FALSE(fixture.guide.touring());
    CHECK(fixture.entered_two == 0);
    CHECK(fixture.memory->hints.gone == std::vector<std::string>{"first", "second"});
    fixture.frame({});
    CHECK_FALSE(fixture.shows("t.hints"));
}

TEST_CASE("a step's view changes are taken back, latest first, at the next step and at the tour's end") {
    // #935: what a step switches on lasts only while that step shows.
    Fixture fixture;
    std::vector<std::string> undone;
    fixture.guide.set_steps({{.card = "t.step.one",
                              .text = {},
                              .on_enter =
                                  [&] {
                                      fixture.guide.keep_undo([&] { undone.emplace_back("one, first"); });
                                      fixture.guide.keep_undo([&] { undone.emplace_back("one, second"); });
                                  }},
                             {.card = "t.step.two", .text = {}, .on_enter = [&] {
                                  fixture.guide.keep_undo([&] { undone.emplace_back("two"); });
                              }}});
    const auto press = [&](std::size_t from_end) {
        std::vector<kinetra::Vec2> step;
        for (const auto &entry : fixture.guide.explained().entries())
            if (!entry.world && (entry.card == "t.step.one" || entry.card == "t.step.two"))
                step.push_back(entry.rect.center());
        REQUIRE(step.size() >= from_end);
        fixture.frame(click_at(step[step.size() - from_end]));
        fixture.frame({});
    };
    fixture.guide.start_tour_if_due(true);
    fixture.frame({});
    CHECK(undone.empty());
    press(2); // Next
    CHECK(undone == std::vector<std::string>{"one, second", "one, first"});
    press(1); // Skip
    CHECK_FALSE(fixture.guide.touring());
    CHECK(undone == std::vector<std::string>{"one, second", "one, first", "two"});
    // `?` starts the tour again from its first step; `?` again ends it and takes it back.
    undone.clear();
    fixture.frame(click_at(Guide::help_rect().center()));
    fixture.frame({});
    REQUIRE(fixture.guide.touring());
    fixture.frame(click_at(Guide::help_rect().center()));
    CHECK_FALSE(fixture.guide.touring());
    CHECK(undone == std::vector<std::string>{"one, second", "one, first"});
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

TEST_CASE("a hint shows the words for keys and mouse, and touch words after a finger") {
    for (const kinetra::Device device :
         {kinetra::Device::none, kinetra::Device::keyboard, kinetra::Device::mouse})
        CHECK(ui::hint_device(device) == ui::InputDevice::keys_and_mouse);
    CHECK(ui::hint_device(kinetra::Device::touch) == ui::InputDevice::touch);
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
            input.next_frame(), fixture.camera, 1.0 / 60, nullptr, false, false,
            [](ui::Frame &screen) { screen.explain({{400, 300}, {40, 40}}, "t.world"); }, live);
    CHECK(asked == 40);
    REQUIRE(fixture.guide.shown());
    CHECK(fixture.guide.shown()->id == "t.world");
    CHECK(fixture.guide.shown()->what == "Live 0.");
    // Without it, the catalog's card again.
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
            input.next_frame(), fixture.camera, 1.0 / 60, nullptr, false, false,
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
    CHECK(given->tour_due);
    CHECK(given->lab == "demo");
    REQUIRE(given->settings);
    CHECK(given->settings->store() == run);
    // Never null: without a store, a memory keeps one of its own.
    const auto without = kinetra_lab::guide_memory(nullptr, "demo");
    REQUIRE(without->store);
    CHECK(dynamic_cast<kinetra_lab::MemoryStore *>(without->store.get()) != nullptr);
}

TEST_CASE("the run's settings start from the settings file, and every lab's memory shares them") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    kinetra_lab::Settings file{.calm = true, .sound_on = false, .volume = 0.5f};
    file.guides["demo"] = kinetra_lab::GuideSettings{.tour_due = false, .hints_gone = {"first"}};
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
    CHECK_FALSE(demo->tour_due);
    CHECK(demo->hints.gone == std::vector<std::string>{"first"});
    CHECK(dotio->tour_due);
    CHECK(dotio->hints.gone.empty());

    // Without a file: Kinetra's defaults.
    const kinetra_lab::RunSettings fresh(std::make_shared<kinetra_lab::MemoryStore>());
    CHECK(fresh.status() == kinetra_lab::Document::Read::fresh);
    CHECK_FALSE(fresh.accessibility()->calm);
    CHECK(fresh.sound()->on);
    CHECK(fresh.sound()->volume == doctest::Approx(kinetra::SoundSettings{}.volume));
}

TEST_CASE("the guide writes the settings file once per change: CALM MODE, SOUND, a hint gone, the tour") {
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

    fixture.first_done = true;
    fixture.frame(input.next_frame());
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 3);
    CHECK(kinetra_lab::RunSettings(store).guide("t").hints_gone == std::vector<std::string>{"first"});

    fixture.guide.start_tour_if_due(true);
    fixture.frame(input.next_frame());
    fixture.frame(input.next_frame());
    CHECK(settings->writes() == 4);
    CHECK_FALSE(kinetra_lab::RunSettings(store).guide("t").tour_due);
    // A memory of the next run starts where this one ended.
    const auto next = kinetra_lab::guide_memory(store, "t");
    CHECK_FALSE(next->tour_due);
    CHECK(next->hints.gone == std::vector<std::string>{"first"});
}

TEST_CASE("a setting left out of the run's set is neither taken from the file nor written") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    kinetra_lab::Settings file{.calm = true, .sound_on = false, .volume = 0.5f};
    file.guides["t"] = kinetra_lab::GuideSettings{.tour_due = false, .hints_gone = {"first"}};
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
    SUBCASE("the tour seen") {
        const auto settings = run(SavedSetting::tour_seen);
        Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
        CHECK(fixture.memory->tour_due);
        fixture.guide.start_tour_if_due(true);
        fixture.frame(input.next_frame());
        CHECK(settings->writes() == 0);
    }
    SUBCASE("the hints gone") {
        const auto settings = run(SavedSetting::hints_gone);
        Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
        CHECK(fixture.memory->hints.gone.empty());
        fixture.first_done = true;
        fixture.frame(input.next_frame());
        CHECK(fixture.memory->hints.gone == std::vector<std::string>{"first"});
        CHECK(settings->writes() == 0);
    }
}

TEST_CASE("two runs over one store keep each other's tours and hints; CALM MODE is the last writer's") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto first = std::make_shared<kinetra_lab::RunSettings>(store);
    const auto second = std::make_shared<kinetra_lab::RunSettings>(store);
    Fixture demo(kinetra_lab::lab_memory(first, "demo"));
    Fixture dotio(kinetra_lab::lab_memory(second, "dotio"));
    kinetra::SyntheticInput input;

    // The second run sees Dotio's tour; then the first turns CALM MODE on, from its old reading.
    dotio.guide.start_tour_if_due(true);
    dotio.frame(input.next_frame());
    CHECK(second->writes() == 1);
    first->accessibility()->calm = true;
    demo.first_done = true;
    demo.frame(input.next_frame());
    CHECK(first->writes() == 1);

    const kinetra_lab::RunSettings next(store);
    CHECK(next.accessibility()->calm);
    CHECK_FALSE(next.guide("dotio").tour_due);
    CHECK(next.guide("demo").hints_gone == std::vector<std::string>{"first"});
    // The merge does not count as a change of its own: an unchanged frame writes nothing.
    demo.frame(input.next_frame());
    dotio.frame(input.next_frame());
    CHECK(first->writes() == 1);
    CHECK(second->writes() == 1);
}

TEST_CASE("a newer build's settings file is kept, and a refused write is not tried again") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const std::string newer = R"({"format":"kinetra-lab.settings","version":2,"data":{}})";
    REQUIRE(store->write(kinetra_lab::settings_entry, newer));
    const auto settings = std::make_shared<kinetra_lab::RunSettings>(store);
    CHECK(settings->status() == kinetra_lab::Document::Read::newer);
    Fixture fixture(kinetra_lab::lab_memory(settings, "t"));
    settings->accessibility()->calm = true;
    CHECK_FALSE(settings->keep(*fixture.memory));
    CHECK_FALSE(settings->keep(*fixture.memory));
    CHECK(settings->writes() == 0);
    CHECK(store->read(kinetra_lab::settings_entry) == newer);
}

TEST_CASE("a memory without run settings writes nothing") {
    Fixture fixture;
    kinetra::SyntheticInput input;
    fixture.memory->accessibility->calm = true;
    fixture.first_done = true;
    fixture.frame(input.next_frame());
    CHECK(fixture.memory->store->entries().empty());
}
