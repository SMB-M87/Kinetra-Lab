#include "watch_helpers.h"

#include "skatepark/controls.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/screen_words.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/theme.h"

#include <glad/glad.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ui = kinetra::ui;
using kinetra::Key;
using kinetra::Runtime;
using kinetra::Vec2;
using skatepark::ScreenWords;
using skatepark::testing::desktop;
using skatepark::testing::phone;
using skatepark::testing::phone_on_its_side;

namespace {

int counted;
PFNGLDRAWARRAYSPROC real_arrays;
PFNGLDRAWELEMENTSPROC real_elements;
PFNGLDRAWELEMENTSINSTANCEDPROC real_instanced;

void APIENTRY count_arrays(GLenum mode, GLint first, GLsizei count) {
    ++counted;
    real_arrays(mode, first, count);
}
void APIENTRY count_elements(GLenum mode, GLsizei count, GLenum type, const void *indices) {
    ++counted;
    real_elements(mode, count, type, indices);
}
void APIENTRY count_instanced(GLenum mode, GLsizei count, GLenum type, const void *indices, GLsizei many) {
    ++counted;
    real_instanced(mode, count, type, indices, many);
}

struct DrawCounter {
    DrawCounter() {
        real_arrays = glad_glDrawArrays;
        real_elements = glad_glDrawElements;
        real_instanced = glad_glDrawElementsInstanced;
        glad_glDrawArrays = count_arrays;
        glad_glDrawElements = count_elements;
        glad_glDrawElementsInstanced = count_instanced;
    }
    ~DrawCounter() {
        glad_glDrawArrays = real_arrays;
        glad_glDrawElements = real_elements;
        glad_glDrawElementsInstanced = real_instanced;
    }
    DrawCounter(const DrawCounter &) = delete;
    DrawCounter &operator=(const DrawCounter &) = delete;

    static int draws(const std::function<void()> &picture) {
        counted = 0;
        picture();
        return counted;
    }
};

struct Screen {
    explicit Screen(Vec2 size)
        : runtime("Skatepark draws", static_cast<int>(size.x), static_cast<int>(size.y)),
          session(skatepark::create_session(
              skatepark::testing::watched_park(), {},
              kinetra_lab::window_guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "skatepark"))) {
        input.move_to(size / 2);
        frames();
    }

    void frames(int count = 3) {
        for (int i = 0; i < count; ++i)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    }
    void tap(Key key) {
        input.tap(key);
        frames();
    }
    void click(Vec2 at) {
        input.move_to(at).click();
        frames();
        input.move_to(runtime.camera.viewport / 2);
        frames();
    }
    void click(std::string_view card) {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card) {
                click(entry.rect.center());
                return;
            }
        FAIL("no " << card);
    }
    int on_screen() {
        const DrawCounter counter;
        const auto &viewport = runtime.camera.viewport;
        const auto eye = session->build().open() ? session->build().eye(viewport)
                         : session->watch()      ? skatepark::eye_camera(session->watch()->eye(), viewport)
                                                 : skatepark::eye_camera(session->eye(), viewport);
        const auto &scene = session->watch() ? session->watch()->scene() : session->scene();
        session->render(runtime);
        const int all = DrawCounter::draws([&] { session->render(runtime); });
        const int behind = DrawCounter::draws([&] {
            runtime.begin(scene.light.horizon);
            runtime.draw(scene, eye);
            runtime.end();
        });
        CHECK(behind > 0);
        return all - behind;
    }

    Runtime runtime;
    std::unique_ptr<skatepark::RideSession> session;
    kinetra::SyntheticInput input;
};

constexpr std::array screens{desktop, phone, phone_on_its_side, Vec2{320, 568}};
constexpr int panels_and_words = 2, graph = 2, help_over_words = 1, words_under_a_panel = 2;

struct Picture {
    std::vector<std::uint8_t> pixels;
    int draws{};
};

using Drawing = std::function<void(ui::Frame &, ScreenWords &)>;

Picture picture_of(Runtime &runtime, const Drawing &drawing, const ui::Theme &theme = skatepark::theme()) {
    const DrawCounter counter;
    const kinetra::Input input = kinetra::SyntheticInput{}.next_frame();
    Picture picture;
    picture.draws = DrawCounter::draws([&] {
        runtime.begin({0.4f, 0.6f, 0.8f});
        ui::FrameState state;
        ui::Frame frame(input, theme, 1, state, &runtime);
        ScreenWords words;
        drawing(frame, words);
        words.draw(runtime, theme);
        runtime.end();
    });
    picture.pixels = runtime.reader().frame().rgba;
    return picture;
}

}

TEST_CASE("Text and panels take two draws in RIDE, WATCH and BUILD, and two more with FRAME TIMES") {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        Screen screen(size);
        CHECK(screen.on_screen() == panels_and_words);
        screen.tap(Key::control);
        screen.click("skatepark.settings.frame_times");
        screen.tap(Key::control);
        CHECK(screen.on_screen() == panels_and_words + graph);
        screen.tap(Key::v);
        REQUIRE(screen.session->watch());
        CHECK(screen.on_screen() == panels_and_words + graph);
        screen.tap(Key::control);
        screen.click("skatepark.settings.frame_times");
        screen.tap(Key::control);
        CHECK(screen.on_screen() == panels_and_words);
        screen.tap(Key::v);
        screen.tap(Key::b);
        REQUIRE(screen.session->build().open());
        CHECK(screen.on_screen() == panels_and_words);
    }
}

TEST_CASE("A finger's stick, POP and TRICK come in the same two draws") {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        Screen screen(size);
        screen.input.touch_tap(1, {size.x / 2, size.y / 3});
        screen.frames();
        REQUIRE(screen.session->device() == kinetra::Device::touch);
        CHECK(screen.on_screen() == panels_and_words);
        screen.tap(Key::v);
        screen.input.touch_tap(1, {size.x / 2, size.y / 3});
        screen.frames();
        REQUIRE(screen.session->watch());
        CHECK(screen.on_screen() == panels_and_words);
    }
}

TEST_CASE(
    "With FRAME TIMES on, a thumb that steers and a finger on GIF cost no draw more, in one row or two") {
    constexpr auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);
    for (const Vec2 size : {Vec2{320, 568}, Vec2{360, 640}, phone}) {
        CAPTURE(size.x);
        Screen screen(size);
        screen.tap(Key::control);
        screen.click("skatepark.settings.frame_times");
        screen.tap(Key::control);
        const auto steered = [&] {
            screen.input.touch_tap(3, {size.x / 2, size.y / 3});
            screen.frames();
            REQUIRE(screen.session->device() == kinetra::Device::touch);
            CHECK(screen.on_screen() == panels_and_words + graph);
            screen.input.touch_down(1, {90, size.y - 104});
            screen.frames();
            CHECK(screen.on_screen() == panels_and_words + graph);
            screen.input.touch_down(2, gif.center());
            screen.frames();
            CHECK(screen.on_screen() == panels_and_words + graph);
            screen.input.touch_up(2);
            screen.frames(1);
            CHECK(screen.on_screen() == panels_and_words + graph);
            screen.input.touch_up(1);
            screen.frames();
        };
        steered();
        screen.tap(Key::v);
        REQUIRE(screen.session->watch());
        steered();
        screen.tap(Key::v);
        screen.tap(Key::b);
        REQUIRE(screen.session->build().open());
        CHECK(screen.on_screen() == panels_and_words + graph);
    }
}

TEST_CASE("The help costs one draw more before its card comes") {
    for (const Vec2 size : {desktop, phone}) {
        CAPTURE(size.x);
        Screen screen(size);
        screen.click(kinetra::SettingsOverlay::help_rect().center());
        REQUIRE(screen.session->explaining());
        CHECK(screen.on_screen() == panels_and_words + help_over_words);
    }
}

TEST_CASE("Words under a later panel stay under it, and words beside it wait for the same draw") {
    Runtime runtime("Skatepark words", 320, 240);
    runtime.reader().read_back(true);
    const ui::Rect first{{40, 40}, {80, 30}};
    const auto theme = skatepark::theme();
    const auto plain = [&](ui::Rect second) {
        return picture_of(runtime, [&](ui::Frame &frame, ScreenWords &) {
            ui::draw_text_button(*frame.runtime(), theme, first, "WATCH", 1, false);
            ui::draw_text_button(*frame.runtime(), theme, second, "RIDE", 1, true);
        });
    };
    const auto waited = [&](ui::Rect second) {
        return picture_of(runtime, [&](ui::Frame &frame, ScreenWords &words) {
            skatepark::draw_button(frame, first, "WATCH", false, words);
            skatepark::draw_button(frame, second, "RIDE", true, words);
        });
    };
    for (const Vec2 at : {Vec2{70, 45}, Vec2{60, 55}, Vec2{40, 40}, Vec2{119, 60}}) {
        CAPTURE(at.x);
        const auto one = plain({at, {80, 30}}), other = waited({at, {80, 30}});
        CHECK(one.pixels == other.pixels);
        CHECK(other.draws == 4);
    }
    const auto one = plain({{130, 40}, {80, 30}}), other = waited({{130, 40}, {80, 30}});
    CHECK(one.pixels == other.pixels);
    CHECK(one.draws == 4);
    CHECK(other.draws == 2);
}

TEST_CASE("The strip, the stick and the toolbar look as Kinetra draws them, over words too") {
    Runtime runtime("Skatepark strip", 320, 240);
    runtime.reader().read_back(true);
    const auto theme = skatepark::theme();
    const std::vector<ui::StatusRow> rows{
        {{"Speed", "12 km/h"}, {.name = "", .value = "Running", .dot = theme.colors.on}},
        {{.name = "Full", .value = "47%", .meter = 0.47}}};
    auto controls = skatepark::ride_touch_controls();
    kinetra::SyntheticInput fingers;
    fingers.touch_tap(1, {160, 80});
    auto actions = controls.read(fingers.next_frame(), skatepark::bindings(), {}, {320, 240});
    fingers.touch_down(2, {50, 190});
    actions = controls.read(fingers.next_frame(), skatepark::bindings(), actions, {320, 240});
    fingers.touch_move(2, {100, 180});
    controls.read(fingers.next_frame(), skatepark::bindings(), actions, {320, 240});
    REQUIRE(controls.shown());
    kinetra::SettingsOverlay settings({});
    settings.show_gif_button(kinetra::GifButton::shown);
    SUBCASE("settings closed") {
    }
    SUBCASE("settings open") {
        kinetra::SyntheticInput keys;
        settings.update(keys.tap(Key::control).next_frame(), runtime.camera);
        settings.update(keys.next_frame(), runtime.camera);
        REQUIRE(settings.visible());
    }
    for (const Vec2 pointer : {Vec2{160, 120}, Vec2{20, 10}, Vec2{100, 10}})
        for (const Vec2 corner : {Vec2{4, 60}, Vec2{4, 236}, Vec2{60, 200}, Vec2{180, 236}}) {
            CAPTURE(pointer.x);
            CAPTURE(corner.y);
            kinetra::SyntheticInput mouse;
            mouse.move_to(pointer);
            settings.update(mouse.next_frame(), runtime.camera);
            const auto layout = ui::status_strip_layout(theme, rows, corner, 300, 1);
            const Vec2 under_the_panel = settings.screen_point({320, 240}, kinetra::Vec2{100, 12});
            const ui::Rect mark{settings.visible() ? under_the_panel : Vec2{90, 180}, {20, 16}};
            const auto plain = picture_of(runtime, [&](ui::Frame &frame, ScreenWords &) {
                ui::draw_text_button(*frame.runtime(), theme, mark, "3", 1, true);
                ui::draw_status_strip(*frame.runtime(), theme, rows, layout, 1);
                controls.draw(*frame.runtime(), theme);
                settings.draw(*frame.runtime(), theme);
            });
            const auto waited = picture_of(runtime, [&](ui::Frame &frame, ScreenWords &words) {
                skatepark::draw_button(frame, mark, "3", true, words);
                skatepark::draw_strip(frame, rows, layout, 1, words);
                skatepark::draw_controls(frame, controls.states(), {320, 240}, words);
                skatepark::draw_settings(frame, settings, pointer, words);
            });
            CHECK(plain.pixels == waited.pixels);
            CHECK(waited.draws < plain.draws);
        }
}

namespace {

ui::TouchControlState touch_button(std::string label, Vec2 center, float radius = 26, bool held = false) {
    return {.kind = ui::TouchControlKind::button,
            .label = std::move(label),
            .center = center,
            .radius = radius,
            .held = held};
}

ui::TouchControlState touch_stick(std::string label, Vec2 origin, Vec2 knob, float radius = 40,
                                  bool held = true) {
    return {.kind = ui::TouchControlKind::stick,
            .label = std::move(label),
            .center = origin,
            .origin = origin,
            .radius = radius,
            .knob = knob,
            .held = held};
}

struct Compared {
    Picture kinetra, waited;
};

Compared compare_controls(Runtime &runtime, const std::vector<ui::TouchControlState> &controls,
                          const std::optional<ui::Rect> &under, const std::optional<ui::Rect> &over) {
    const auto theme = skatepark::theme();
    const Vec2 viewport = runtime.camera.viewport;
    const auto kinetra = picture_of(runtime, [&](ui::Frame &frame, ScreenWords &) {
        if (under)
            ui::draw_text_button(*frame.runtime(), theme, *under, "WATCH", 1, false);
        ui::draw_touch_controls(*frame.runtime(), theme, controls, ui::touch_scale(viewport));
        if (over)
            ui::draw_text_button(*frame.runtime(), theme, *over, "RIDE", 1, true);
    });
    const auto waited = picture_of(runtime, [&](ui::Frame &frame, ScreenWords &words) {
        if (under)
            skatepark::draw_button(frame, *under, "WATCH", false, words);
        skatepark::draw_controls(frame, controls, viewport, words);
        if (over)
            skatepark::draw_button(frame, *over, "RIDE", true, words);
    });
    return {kinetra, waited};
}

}

TEST_CASE("A stick's label above its ring goes under what is drawn over it later") {
    Runtime runtime("Skatepark stick label", 320, 240);
    runtime.reader().read_back(true);
    const std::vector controls{touch_stick("LOOK HERE", {100, 120}, {})};
    const auto over = compare_controls(runtime, controls, std::nullopt, ui::Rect{{70, 60}, {60, 18}});
    CHECK(over.kinetra.pixels == over.waited.pixels);
    CHECK(over.waited.draws == 4);
    const auto beside = compare_controls(runtime, controls, std::nullopt, ui::Rect{{200, 60}, {60, 18}});
    CHECK(beside.kinetra.pixels == beside.waited.pixels);
    CHECK(beside.waited.draws == panels_and_words);
}

TEST_CASE("Touch controls over each other keep their order, and beside each other share the two draws") {
    Runtime runtime("Skatepark controls", 320, 240);
    runtime.reader().read_back(true);
    const auto over =
        compare_controls(runtime, {touch_button("POP", {100, 120}), touch_button("TRICK", {112, 122})},
                         std::nullopt, std::nullopt);
    CHECK(over.kinetra.pixels == over.waited.pixels);
    CHECK(over.waited.draws == 4);
    const auto beside =
        compare_controls(runtime, {touch_button("POP", {100, 120}), touch_button("TRICK", {180, 122})},
                         std::nullopt, std::nullopt);
    CHECK(beside.kinetra.pixels == beside.waited.pixels);
    CHECK(beside.waited.draws == panels_and_words);
}

TEST_CASE("Words beside the strip lie under its shadow") {
    Runtime runtime("Skatepark shadow", 320, 240);
    runtime.reader().read_back(true);
    ui::Theme theme = skatepark::theme();
    theme.metrics.shadow = {0, 0, 0, 0.5f};
    theme.metrics.shadow_offset = {3, 4};
    theme.metrics.shadow_blur = 6;
    const std::vector<ui::StatusRow> rows{{{"Speed", "12 km/h"}}};
    const auto layout = ui::status_strip_layout(theme, rows, {20, 120}, 200, 1);
    const ui::Rect word{{layout.panel.right() + 1, layout.panel.top()}, {24, 18}};
    const auto kinetra = picture_of(
        runtime,
        [&](ui::Frame &frame, ScreenWords &) {
            ui::draw_text_button(*frame.runtime(), theme, word, "RIDE", 1, true);
            ui::draw_status_strip(*frame.runtime(), theme, rows, layout, 1);
        },
        theme);
    const auto waited = picture_of(
        runtime,
        [&](ui::Frame &frame, ScreenWords &words) {
            skatepark::draw_button(frame, word, "RIDE", true, words);
            skatepark::draw_strip(frame, rows, layout, 1, words);
        },
        theme);
    CHECK(kinetra.pixels == waited.pixels);
}

TEST_CASE("A stick's knob dragged past its ring covers the words it reaches") {
    Runtime runtime("Skatepark knob", 320, 240);
    runtime.reader().read_back(true);
    const ui::Rect word{{142, 111}, {50, 18}};
    const auto dragged =
        compare_controls(runtime, {touch_stick("", {100, 120}, {40, 0})}, word, std::nullopt);
    CHECK(dragged.kinetra.pixels == dragged.waited.pixels);
    CHECK(dragged.waited.draws == dragged.kinetra.draws);
    const auto at_rest = compare_controls(runtime, {touch_stick("", {100, 120}, {})}, word, std::nullopt);
    CHECK(at_rest.kinetra.pixels == at_rest.waited.pixels);
    CHECK(at_rest.waited.draws == panels_and_words);
}

namespace {

struct Part {
    Drawing whole, waiting;
};

class Heap {
  public:
    Heap(std::uint32_t seed, const ui::Theme &theme, Vec2 viewport)
        : random_(seed), theme_(theme), viewport_(viewport) {}

    std::vector<Part> parts() & {
        std::vector<Part> parts;
        const int before = below(4), after = below(3);
        for (int i = 0; i < before; ++i)
            parts.push_back(below(3) ? button() : strip());
        if (below(2))
            parts.push_back(below(2) ? controls() : any_controls());
        for (int i = 0; i < after; ++i)
            parts.push_back(below(3) ? button() : strip());
        if (below(2))
            parts.push_back(toolbar());
        return parts;
    }

  private:
    int below(int count) { return static_cast<int>(random_() % static_cast<std::uint32_t>(count)); }
    Vec2 somewhere() {
        const int x = below(static_cast<int>(viewport_.x)), y = below(static_cast<int>(viewport_.y));
        return {static_cast<float>(x), static_cast<float>(y)};
    }

    Part button() {
        const std::array<std::string, 5> labels{"RIDE", "CAMERA", "", "8", "WIDER THAN ITS OWN BUTTON"};
        const std::string &label = labels.at(static_cast<std::size_t>(below(5)));
        const Vec2 corner = somewhere();
        const int wide = below(70), high = below(20);
        const ui::Rect rect{corner, {static_cast<float>(12 + wide), static_cast<float>(12 + high)}};
        const bool lit = below(2) == 1;
        return {[=, this](ui::Frame &frame, ScreenWords &) {
                    ui::draw_text_button(*frame.runtime(), theme_, rect, label, 1, lit);
                },
                [=](ui::Frame &frame, ScreenWords &words) {
                    skatepark::draw_button(frame, rect, label, lit, words);
                }};
    }
    Part strip() {
        std::vector<ui::StatusRow> rows{{{"Speed", "12 km/h"}}};
        if (below(2))
            rows.front().push_back({.name = "", .value = "Running", .dot = theme_.colors.on});
        if (below(2))
            rows.push_back({{.name = "Full", .value = "47%", .meter = 0.47}});
        if (below(4) == 0)
            rows.clear();
        const float scale = below(2) ? 1.f : 0.8f;
        const float room = below(2) ? 260.f : 70.f;
        const auto layout = ui::status_strip_layout(theme_, rows, somewhere(), room, scale);
        return {[=, this](ui::Frame &frame, ScreenWords &) {
                    ui::draw_status_strip(*frame.runtime(), theme_, rows, layout, scale);
                },
                [=](ui::Frame &frame, ScreenWords &words) {
                    skatepark::draw_strip(frame, rows, layout, scale, words);
                }};
    }
    Part controls() {
        auto controls = skatepark::ride_touch_controls();
        kinetra::SyntheticInput fingers;
        fingers.touch_tap(1, viewport_ / 2);
        auto actions = controls.read(fingers.next_frame(), skatepark::bindings(), {}, viewport_);
        const Vec2 stick = controls.states()[0].center, pop = controls.states()[1].center;
        fingers.touch_down(2, stick);
        if (below(2))
            fingers.touch_down(3, pop);
        actions = controls.read(fingers.next_frame(), skatepark::bindings(), actions, viewport_);
        fingers.touch_move(2, somewhere());
        controls.read(fingers.next_frame(), skatepark::bindings(), actions, viewport_);
        REQUIRE(controls.shown());
        return {[=, this](ui::Frame &frame, ScreenWords &) { controls.draw(*frame.runtime(), theme_); },
                [=, this](ui::Frame &frame, ScreenWords &words) {
                    skatepark::draw_controls(frame, controls.states(), viewport_, words);
                }};
    }
    Part any_controls() {
        const std::array<std::string, 4> labels{"POP", "TRICK", "", "STEER AND LOOK"};
        std::vector<ui::TouchControlState> states;
        for (int left = 1 + below(3); left > 0; --left) {
            const std::string &label = labels.at(static_cast<std::size_t>(below(4)));
            const Vec2 at = somewhere();
            const float radius = static_cast<float>(14 + below(20));
            const float reach = below(2) ? radius : -radius;
            const Vec2 knob = below(2) ? Vec2{reach, 0} : Vec2{0, reach};
            const bool stick = below(2) == 1, held = below(2) == 1;
            states.push_back(stick ? touch_stick(label, at, knob, radius, held)
                                   : touch_button(label, at, radius, held));
        }
        const float scale = ui::touch_scale(viewport_);
        return {[=, this](ui::Frame &frame, ScreenWords &) {
                    ui::draw_touch_controls(*frame.runtime(), theme_, states, scale);
                },
                [=, this](ui::Frame &frame, ScreenWords &words) {
                    skatepark::draw_controls(frame, states, viewport_, words);
                }};
    }
    Part toolbar() {
        const auto settings = std::make_shared<kinetra::SettingsOverlay>(std::vector<kinetra::SettingsRow>{});
        if (below(2))
            settings->show_gif_button(kinetra::GifButton::shown);
        const std::array<Vec2, 3> places{Vec2{20, 10}, Vec2{100, 10}, Vec2{160, 120}};
        const Vec2 pointer = places.at(static_cast<std::size_t>(below(3)));
        kinetra::SyntheticInput mouse;
        mouse.move_to(pointer);
        kinetra::Camera2D camera;
        camera.viewport = viewport_;
        settings->update(mouse.next_frame(), camera);
        return {[=, this](ui::Frame &frame, ScreenWords &) { settings->draw(*frame.runtime(), theme_); },
                [=](ui::Frame &frame, ScreenWords &words) {
                    skatepark::draw_settings(frame, *settings, pointer, words);
                }};
    }

    std::mt19937 random_;
    const ui::Theme &theme_;
    Vec2 viewport_;
};

std::vector<std::uint8_t> inside(const std::vector<std::uint8_t> &pixels, int width, ui::Rect area) {
    constexpr std::size_t channels = 4, colors = 3;
    const auto row = static_cast<std::size_t>(width);
    std::vector<std::uint8_t> cut;
    for (auto y = static_cast<std::size_t>(area.top()); y < static_cast<std::size_t>(area.bottom()); ++y)
        for (auto x = static_cast<std::size_t>(area.left()); x < static_cast<std::size_t>(area.right()); ++x)
            for (std::size_t channel = 0; channel < colors; ++channel)
                cut.push_back(pixels.at((y * row + x) * channels + channel));
    return cut;
}

}

TEST_CASE("Whatever lies over what, the screen looks as if each part was drawn whole in its turn") {
    constexpr Vec2 size{200, 160};
    Runtime runtime("Skatepark heap", static_cast<int>(size.x), static_cast<int>(size.y));
    runtime.reader().read_back(true);
    ui::Theme theme = skatepark::theme();
    SUBCASE("Skatepark's own look") {
    }
    SUBCASE("square panels with a shadow") {
        theme.metrics.corner_radius = 0;
        theme.metrics.shadow = {0, 0, 0, 0.5f};
        theme.metrics.shadow_offset = {3, 4};
        theme.metrics.shadow_blur = 6;
    }
    const auto drawn = [&](const std::vector<Part> &parts, Drawing Part::*how) {
        return picture_of(
            runtime,
            [&](ui::Frame &frame, ScreenWords &words) {
                for (const auto &part : parts)
                    (part.*how)(frame, words);
            },
            theme);
    };
    int fewer = 0;
    for (std::uint32_t seed = 1; seed <= 150; ++seed) {
        CAPTURE(seed);
        Heap heap(seed, theme, size);
        const auto parts = heap.parts();
        const auto whole = drawn(parts, &Part::whole), waiting = drawn(parts, &Part::waiting);
        CHECK(whole.pixels == waiting.pixels);
        CHECK(waiting.draws <= whole.draws);
        fewer += waiting.draws < whole.draws;
    }
    CHECK(fewer > 0);
}

TEST_CASE("Words are drawn once, and nothing waiting takes no draw") {
    Runtime runtime("Skatepark once", 200, 160);
    runtime.reader().read_back(true);
    int written = 0;
    const auto twice = picture_of(runtime, [&](ui::Frame &frame, ScreenWords &words) {
        words.add({{10, 10}, {20, 20}}, [&](Runtime &, const ui::Theme &) { ++written; });
        words.draw(*frame.runtime(), frame.theme());
        CHECK(written == 1);
        words.draw(*frame.runtime(), frame.theme());
    });
    CHECK(written == 1);
    const auto nothing = picture_of(runtime, [](ui::Frame &, ScreenWords &) {});
    CHECK(twice.draws == nothing.draws);
    CHECK(twice.pixels == nothing.pixels);
}

TEST_CASE("SETTINGS and GIF light up under the pointer as Kinetra lights them, on every screen") {
    for (const Vec2 size : {desktop, phone}) {
        CAPTURE(size.x);
        Screen screen(size);
        screen.runtime.reader().read_back(true);
        const ui::Rect settings_cell = ui::inset(
            kinetra::SettingsOverlay::toolbar_cell(0, kinetra::SettingsOverlay::settings_button_right), 6);
        const ui::Rect gif_cell = ui::inset(kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown), 6);
        const auto as_kinetra = [&](Vec2 pointer) {
            kinetra::SettingsOverlay settings({});
            settings.show_gif_button(kinetra::GifButton::shown);
            settings.update(kinetra::SyntheticInput{}.move_to(pointer).next_frame(), screen.runtime.camera);
            screen.runtime.begin({0, 0, 0});
            settings.draw(screen.runtime, screen.runtime.theme());
            screen.runtime.end();
            return screen.runtime.reader().frame().rgba;
        };
        const auto check_toolbar = [&](Vec2 pointer) {
            CAPTURE(pointer.x);
            screen.input.move_to(pointer);
            screen.frames();
            screen.session->render(screen.runtime);
            const auto shown = screen.runtime.reader().frame().rgba;
            const auto wanted = as_kinetra(pointer);
            const int width = static_cast<int>(size.x);
            CHECK(inside(shown, width, settings_cell) == inside(wanted, width, settings_cell));
            CHECK(inside(shown, width, gif_cell) == inside(wanted, width, gif_cell));
        };
        const auto check_all = [&] {
            for (const Vec2 pointer : {settings_cell.center(), gif_cell.center(), size / 2})
                check_toolbar(pointer);
        };
        check_all();
        screen.tap(Key::v);
        REQUIRE(screen.session->watch());
        check_all();
        screen.tap(Key::v);
        screen.tap(Key::b);
        REQUIRE(screen.session->build().open());
        check_all();
    }
}

TEST_CASE("A stick held over the strip costs two draws more, and none once it is let go") {
    for (const Vec2 size : {phone, Vec2{320, 568}}) {
        CAPTURE(size.x);
        Screen screen(size);
        screen.input.touch_tap(1, {size.x / 2, size.y / 3});
        screen.frames();
        REQUIRE(screen.session->device() == kinetra::Device::touch);
        const auto entries = screen.session->explained().entries();
        const auto strip = std::ranges::find(entries, "skatepark.hud.strip", &ui::ExplainEntry::card);
        REQUIRE(strip != entries.end());
        CHECK(screen.on_screen() == panels_and_words);
        const Vec2 on_the_strip{strip->rect.left() + 2, strip->rect.center().y};
        REQUIRE(on_the_strip.x < size.x / 2);
        screen.input.touch_down(2, on_the_strip);
        screen.frames();
        CHECK(screen.on_screen() == panels_and_words + words_under_a_panel);
        screen.input.touch_up(2);
        screen.frames();
        CHECK(screen.on_screen() == panels_and_words);
    }
}

TEST_CASE("The mark of a watched rider costs two draws more only while it lies behind a button") {
    Screen screen(desktop);
    screen.tap(Key::v);
    REQUIRE(screen.session->watch());
    for (int i = 0; i < 3 && screen.session->watch()->view() != skatepark::WatchView::free; ++i)
        screen.tap(Key::c);
    REQUIRE(screen.session->watch()->view() == skatepark::WatchView::free);
    screen.tap(Key::p);
    REQUIRE(screen.session->watch()->paused());
    const auto mark = [&] {
        const auto &watch = *screen.session->watch();
        return skatepark::mark_rect(skatepark::eye_camera(watch.eye(), desktop),
                                    watch.seen().at(watch.chosen().value()));
    };
    REQUIRE(mark());
    CHECK(screen.on_screen() == panels_and_words);
    const ui::Rect button = skatepark::watch_button_rect(skatepark::WatchAction::next, desktop);
    const auto behind_it = [&] {
        const ui::Rect at = mark().value();
        return kinetra::Aabb{at.corner, at.corner + at.size}.overlaps(
            {button.corner + Vec2{1, 1}, button.corner + button.size - Vec2{1, 1}});
    };
    const auto turn = [&](Key key) {
        screen.input.press(key);
        screen.frames(1);
        screen.input.release(key);
        screen.frames(1);
    };
    for (int i = 0; i < 200 && mark() && !behind_it(); ++i) {
        const Vec2 off = button.center() - mark()->center();
        if (std::abs(off.x) > std::abs(off.y))
            turn(off.x > 0 ? Key::left : Key::right);
        else
            turn(off.y > 0 ? Key::up : Key::down);
    }
    REQUIRE(mark());
    REQUIRE(behind_it());
    CHECK(screen.on_screen() == panels_and_words + words_under_a_panel);
}
