#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/detail/floor_panel.h"
#include "i4sim/presentation/detail/pen.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/testing/failing_store.h"
#include "i4sim/testing/floor_screen.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/ui/cards.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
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

bool shows_color(Runtime &runtime, Vec2 point, Color color) {
    const auto &frame = runtime.reader().frame();
    const auto pixel =
        (std::size_t(point.y) * std::size_t(frame.width) + std::size_t(point.x)) * std::size_t{4};
    const auto close = [&](std::size_t channel, float wanted) {
        return std::abs(float(frame.rgba.at(pixel + channel)) - wanted * 255) < 4;
    };
    return close(0, color.r) && close(1, color.g) && close(2, color.b);
}

struct Ink {
    float left{}, right{}, top{}, bottom{};
    int pixels{};
};

Ink ink_in(Runtime &runtime, kinetra::ui::Rect rect, Color color) {
    const auto &frame = runtime.reader().frame();
    const auto level = [&](Vec2 at, std::size_t channel) {
        const auto pixel =
            (std::size_t(at.y) * std::size_t(frame.width) + std::size_t(at.x)) * std::size_t{4};
        return float(frame.rgba.at(pixel + channel)) / 255;
    };
    const std::array back{level(rect.corner, 0), level(rect.corner, 1), level(rect.corner, 2)};
    const std::array toward{color.r - back[0], color.g - back[1], color.b - back[2]};
    const auto inked = [&](Vec2 at) {
        std::array<float, 3> mixed{};
        float along = 0, whole = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            mixed[i] = level(at, i) - back[i];
            along += mixed[i] * toward[i];
            whole += toward[i] * toward[i];
        }
        const float share = along / whole;
        if (share < 0.3f)
            return false;
        for (std::size_t i = 0; i < 3; ++i)
            if (std::abs(mixed[i] - share * toward[i]) > 0.04f)
                return false;
        return true;
    };
    Ink ink;
    for (float x = rect.left(); x < rect.right(); ++x)
        for (float y = rect.top(); y < rect.bottom(); ++y)
            if (inked({x, y})) {
                if (ink.pixels++ == 0) {
                    ink.left = x;
                    ink.top = y;
                }
                ink.right = x;
                ink.top = std::min(ink.top, y);
                ink.bottom = std::max(ink.bottom, y);
            }
    return ink;
}

bool ends_in_dots(Runtime &runtime, kinetra::ui::Rect rect, Color color) {
    const Ink whole = ink_in(runtime, rect, color);
    const float middle = (whole.top + whole.bottom) / 2;
    const Ink upper = ink_in(runtime, {rect.corner, {rect.size.x, middle - rect.top()}}, color);
    return upper.pixels > 0 && whole.right - upper.right > 3;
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
    bool shows(Vec2 point, Color color) { return shows_color(runtime, point, color); }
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

TEST_CASE("the note beside the longest name stays as large as beside a short one") {
    const auto &colors = i4sim::theme().colors;
    const std::array notes{std::pair{FloorKept::saved, colors.on},
                           std::pair{FloorKept::lost, colors.warning}};
    for (const Vec2 size : {Vec2{390, 844}, Vec2{1280, 720}})
        for (const auto &[kept, color] : notes)
            for (const std::string &name :
                 {std::string("WAREHOUSE NORTH WITH TWO AISLE"), std::string(longest_floor_name, 'M')}) {
                CAPTURE(size.x);
                CAPTURE(name);
                REQUIRE(name.size() == longest_floor_name);
                const std::string note =
                    kept == FloorKept::saved ? "saved" : "not saved: the file cannot be written";
                CAPTURE(note);
                Picture picture(int(size.x), int(size.y));
                const auto line = picture.layout().name;
                const auto drawn = [&](const std::string &shown, Color wanted) {
                    picture.editor.label({shown, note, kept});
                    picture.draw();
                    return ink_in(picture.runtime,
                                  {{line.left() - 8, line.top()}, {size.x - line.left() + 8, line.size.y}},
                                  wanted);
                };
                const Ink alone = drawn("A", color), beside = drawn(name, color);
                REQUIRE(alone.pixels > 0);
                REQUIRE(beside.pixels > 0);
                CHECK(std::abs((beside.right - beside.left) - (alone.right - alone.left)) <= 2);
                CHECK(beside.right < line.right());
                const Ink title = drawn(name, colors.bright);
                REQUIRE(title.pixels > 0);
                CHECK(title.left >= line.left());
                CHECK(title.right < beside.left);
            }
}

TEST_CASE("the longest name beside a long note stays as large as the note and ends in dots") {
    const Color bright = i4sim::theme().colors.bright;
    const std::string note = "not saved: the file cannot be written";
    for (const Vec2 size : {i4sim::testing::phone, i4sim::testing::desktop}) {
        CAPTURE(size.x);
        Picture picture(int(size.x), int(size.y));
        const auto line = picture.layout().name;
        const auto drawn = [&](const std::string &name) {
            picture.editor.label({name, note, FloorKept::lost});
            picture.draw();
            return ink_in(picture.runtime, line, bright);
        };
        const Ink letter = drawn("M"), longest = drawn(std::string(longest_floor_name, 'M'));
        REQUIRE(letter.pixels > 0);
        REQUIRE(longest.pixels > 0);
        const float smallest = editor_style::small / editor_style::heading;
        CHECK(longest.bottom - longest.top >= (letter.bottom - letter.top) * smallest - 2);
        if (size.x < size.y)
            CHECK(ends_in_dots(picture.runtime, line, bright));
    }
}

TEST_CASE("text in a box without width is not drawn") {
    Runtime runtime("i4sim pen", 200, 100);
    runtime.reader().read_back(true);
    runtime.set_theme(i4sim::theme());
    const Color color = i4sim::theme().colors.bright;
    for (const float width : {-40.f, 0.f, 60.f}) {
        CAPTURE(width);
        for (int i = 0; i < 2; ++i) {
            REQUIRE(runtime.poll(false));
            runtime.begin(world_background);
            const float end = Pen(runtime).text("not saved", {{100, 40}, {width, 20}}, 1.5f, color);
            CHECK(end == doctest::Approx(100 + std::max(0.f, width)));
            runtime.end();
        }
        CHECK((ink_in(runtime, {{0, 0}, {200, 100}}, color).pixels > 0) == (width > 0));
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

TEST_CASE("the longest name ends in dots inside its card and the grown card, at both sizes") {
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim long names", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        FloorFiles files(store);
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, starting_floor("ANY")));
        REQUIRE_FALSE(files.rename(file, std::string(longest_floor_name, 'M')));
        auto before_it = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(before_it, starting_floor("ANY")));
        i4sim::testing::Screen screen(size, store);
        const auto draw = [&] {
            for (int i = 0; i < 2; ++i) {
                REQUIRE(runtime.poll(false));
                screen.frames(1);
                screen.session->render(runtime);
            }
            CHECK(glGetError() == GL_NO_ERROR);
        };
        const auto theme = kinetra::ui::default_theme();
        const Color bright = theme.style(kinetra::ui::TextRole::heading).color;
        const kinetra::Input idle = SyntheticInput().next_frame();
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(idle, theme, kinetra::MenuLayout(size).scale, state);
        const auto stays_inside = [&](kinetra::ui::Rect name, kinetra::ui::Rect card) {
            const Ink ink = ink_in(runtime, name, bright);
            CHECK(ink.pixels > 0);
            CHECK(ink.right > name.center().x);
            CHECK(ends_in_dots(runtime, name, bright));
            const kinetra::ui::Rect edge{{name.right() + 1, name.top()},
                                         {card.right() - 4 - name.right() - 1, name.size.y}};
            CHECK(ink_in(runtime, edge, bright).pixels == 0);
        };
        draw();
        const auto card = kinetra_lab::testing::rect_of(*screen.session, "i4sim.screen.own", 1);
        REQUIRE(card.has_value());
        stays_inside(kinetra::ui::picture_card_layout(frame, *card).name, *card);
        screen.input.move_to(card->center());
        screen.frames(int(kinetra::card_overlay_seconds * 60) + 5);
        draw();
        const auto grown =
            kinetra::ui::card_overlay_layout(frame, *card, size, changed_text(file.changed, files.now()));
        stays_inside(grown.title, grown.panel);
    }
}

TEST_CASE("the start screen shows a picture of your floor, on its card and in its panel, at both sizes") {
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim your floors", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        const auto store = std::make_shared<i4sim::testing::FailingStore>();
        FloorFiles files(store);
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, starting_floor("ANY")));
        i4sim::testing::Screen screen(size, store);
        const auto draw = [&] {
            for (int i = 0; i < 2; ++i) {
                REQUIRE(runtime.poll(false));
                screen.frames(1);
                screen.session->render(runtime);
            }
            CHECK(glGetError() == GL_NO_ERROR);
        };
        const auto shown_in = [&](kinetra::ui::Rect rect, Color color) {
            for (float y = rect.top(); y < rect.bottom(); y += 2)
                for (float x = rect.left(); x < rect.right(); x += 2)
                    if (shows_color(runtime, {x, y}, color))
                        return true;
            return false;
        };
        draw();
        const auto card = kinetra_lab::testing::rect_of(*screen.session, "i4sim.screen.own");
        REQUIRE(card.has_value());
        const std::array pieces{producer_color::kuka, producer_color::staubli, producer_color::manual,
                                mover_color::normal, plan_color::floor};
        for (const Color color : pieces)
            CHECK(shown_in(*card, color));
        screen.open("i4sim.screen.own");
        draw();
        const FloorPanelLayout panel(size, 4);
        for (const Color color : pieces)
            CHECK(shown_in(panel.picture, color));
        CHECK(shown_in(panel.rows[0], i4sim::theme().colors.accent));
        CHECK_FALSE(shown_in(panel.rows[1], i4sim::theme().colors.accent));
        const auto &colors = i4sim::theme().colors;
        CHECK(shown_in(panel.rows[3], colors.danger));
        CHECK_FALSE(shown_in(panel.rows[2], colors.danger));
        FloorPanelLayout asked = panel;
        asked.ask();
        screen.click("i4sim.floor.delete");
        draw();
        CHECK(shown_in(asked.question, colors.bright));
        CHECK(shown_in(panel.rows[2], colors.danger));
        CHECK_FALSE(shown_in(panel.rows[3], colors.danger));
        CHECK(shown_in(panel.rows[3], colors.accent));
        store->fault = i4sim::testing::FailingStore::Fault::throws;
        screen.click("i4sim.floor.delete_it");
        draw();
        CHECK(shown_in(panel.rows[3], colors.danger));
        CHECK(shown_in(panel.rows[3], colors.warning));
    }
}
