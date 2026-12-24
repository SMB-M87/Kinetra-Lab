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

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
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
constexpr int panels_and_words = 2, graph = 2, help_over_words = 1;

struct Picture {
    std::vector<std::uint8_t> pixels;
    int draws{};
};

using Drawing = std::function<void(ui::Frame &, ScreenWords &)>;

Picture picture_of(Runtime &runtime, const Drawing &drawing) {
    const DrawCounter counter;
    const kinetra::Input input = kinetra::SyntheticInput{}.next_frame();
    const auto theme = skatepark::theme();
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
