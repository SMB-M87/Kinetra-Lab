#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/theme.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>
#include <glad/glad.h>

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

using namespace i4sim;
using kinetra::Color;
using kinetra::GifButton;
using kinetra::Runtime;
using kinetra::SyntheticInput;

namespace {
Vec2 cell(int column, int row) {
    return {float(column) * 240 + 120, float(row) * 240 + 120};
}

struct Picture {
    Runtime runtime;
    FloorEditor editor{starting_floor("MY FLOOR 1")};
    SyntheticInput input{};

    Picture(int width, int height) : runtime("i4sim floor editor", width, height) {
        runtime.reader().read_back(true);
        runtime.set_theme(i4sim::theme());
    }
    FloorEditorLayout layout() const { return {runtime.camera.viewport, GifButton::shown}; }
    Vec2 at(Vec2 place) const { return editor.screen_point(layout(), place); }
    void draw(int frames = 3) {
        for (int i = 0; i < frames; ++i) {
            REQUIRE(runtime.poll(false));
            editor.update(input.next_frame(), runtime.camera.viewport, GifButton::shown, 1.0 / 60);
            runtime.begin(world_background);
            editor.draw(runtime, GifButton::shown, std::nullopt);
            runtime.end();
        }
        CHECK(glGetError() == GL_NO_ERROR);
    }
    void click(Vec2 point) {
        input.move_to(point).click();
        draw();
    }
    bool shows(Vec2 point, Color color) {
        const auto &frame = runtime.reader().frame();
        const auto pixel =
            (std::size_t(point.y) * std::size_t(frame.width) + std::size_t(point.x)) * std::size_t{4};
        const auto close = [&](std::size_t channel, float wanted) {
            return std::abs(float(frame.rgba.at(pixel + channel)) - wanted * 255) < 4;
        };
        return close(0, color.r) && close(1, color.g) && close(2, color.b);
    }
};
}

TEST_CASE("the editor draws every piece in its own cell at both sizes") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(size.x);
        Picture picture(int(size.x), int(size.y));
        picture.draw();
        const Vec2 aside{0, 70};
        CHECK(picture.shows(picture.at(cell(1, 0) + aside), producer_color::kuka));
        CHECK(picture.shows(picture.at(cell(5, 0) + aside), producer_color::staubli));
        CHECK(picture.shows(picture.at(cell(5, 4) + aside), producer_color::viper));
        CHECK(picture.shows(picture.at(cell(1, 4) + aside), producer_color::manual));
        CHECK(picture.shows(picture.at(cell(1, 1)), stop_color(producer_color::kuka)));
        CHECK(picture.shows(picture.at(cell(3, 2)), mover_color::normal));
        CHECK(picture.shows(picture.at(cell(6, 2)), plan_color::floor));
        for (std::size_t i = 0; i < 3; ++i)
            CHECK(picture.shows(picture.layout().tools[i].center() +
                                    (picture.layout().wide ? Vec2{-75, 8} : Vec2{0, -17}),
                                station_color(tool_model(floor_tools[i]).value())));
    }
}

TEST_CASE("a selected piece, a refused cell and a problem each have their outline") {
    Picture picture(1280, 720);
    picture.draw();
    const Vec2 edge{-118, -60};
    CHECK_FALSE(picture.shows(picture.at(cell(1, 0) + edge), mover_color::selection));
    picture.click(picture.at(cell(1, 0)));
    CHECK(picture.shows(picture.at(cell(1, 0) + edge), mover_color::selection));
    picture.input.press_button(kinetra::MouseButton::left);
    picture.draw(1);
    picture.input.move_to(picture.at(cell(5, 0)));
    picture.draw();
    const auto danger = i4sim::theme().colors.danger;
    CHECK(picture.shows(picture.at(cell(5, 0) + edge), danger));
    picture.input.release_button(kinetra::MouseButton::left);
    picture.draw();
    CHECK_FALSE(picture.shows(picture.at(cell(5, 0) + edge), danger));
    picture.click(picture.layout().tools.back().center());
    for (const Vec2 wall : {cell(0, 0), cell(0, 1), cell(1, 2), cell(2, 1)})
        picture.click(picture.at(wall));
    picture.click(picture.at(cell(2, 0)));
    REQUIRE(picture.editor.draft().problems().size() == 1);
    CHECK(picture.shows(picture.at(cell(1, 1) + edge), danger));
}

TEST_CASE("the signs of the size buttons stay readable in a small window") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{800, 480}, Vec2{720, 480}, Vec2{320, 568}}) {
        CAPTURE(size.x);
        Picture picture(int(size.x), int(size.y));
        picture.draw();
        if (!picture.layout().wide)
            picture.click(picture.layout().size.center());
        const auto lit = [&](kinetra::ui::Rect rect) {
            const auto &frame = picture.runtime.reader().frame();
            const auto level = [&](Vec2 at) {
                const auto pixel =
                    (std::size_t(at.y) * std::size_t(frame.width) + std::size_t(at.x)) * std::size_t{4};
                return int(frame.rgba.at(pixel)) + int(frame.rgba.at(pixel + 1)) +
                       int(frame.rgba.at(pixel + 2));
            };
            const Vec2 middle = rect.center();
            const int around = level({rect.left() + 4, rect.top() + 4});
            int across = 0, down = 0;
            for (int step = -4; step <= 4; ++step)
                for (int side = -1; side <= 1; ++side) {
                    const Vec2 along{float(step), float(side)}, upright{float(side), float(step)};
                    across += level(middle + along) > around + 150 ? 1 : 0;
                    down += level(middle + upright) > around + 150 ? 1 : 0;
                }
            return std::pair{across, down};
        };
        for (const auto rect : {picture.layout().narrower, picture.layout().shallower}) {
            const auto [across, down] = lit(rect);
            CHECK(across >= 4);
            CHECK(down < across);
        }
        for (const auto rect : {picture.layout().wider, picture.layout().deeper}) {
            const auto [across, down] = lit(rect);
            CHECK(across >= 6);
            CHECK(down >= 6);
        }
    }
}

TEST_CASE("the editor and its run draw through the session at both sizes") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim new floor", int(size.x), int(size.y));
        auto session = create_session(42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR);
        SyntheticInput input;
        const auto frames = [&](int count) {
            for (int i = 0; i < count; ++i) {
                REQUIRE(runtime.poll(false));
                session->advance(1.0 / 60, input.next_frame(), runtime.camera);
                session->render(runtime);
            }
            CHECK(glGetError() == GL_NO_ERROR);
        };
        const auto click = [&](std::string_view card) {
            CAPTURE(card);
            const auto rect = kinetra_lab::testing::rect_of(*session, card);
            REQUIRE(rect.has_value());
            input.move_to(rect->center()).click();
            frames(3);
        };
        frames(2);
        click("i4sim.screen.new_floor");
        if (session->status() == "Loadscreen")
            click("i4sim.screen.new_floor");
        CHECK(session->status() == "Editing | MY FLOOR 1");
        click("i4sim.editor.run");
        CHECK(session->status() == "MY FLOOR 1 | RUNNING");
        frames(10);
        input.tap(kinetra::Key::control);
        frames(3);
        click("i4sim.editor.back");
        CHECK(session->status() == "Editing | MY FLOOR 1");
    }
}
