#include "i4sim/presentation/detail/blueprint_screen.h"
#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/detail/floor_panel.h"
#include "i4sim/presentation/detail/pen.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/start_cards.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/testing/failing_store.h"
#include "i4sim/testing/floor_screen.h"
#include "i4sim/testing/page.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/temporary_path.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/cards.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>
#include <glad/glad.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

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

std::vector<std::uint8_t> pixels_in(Runtime &runtime, kinetra::ui::Rect box) {
    const auto &frame = runtime.reader().frame();
    std::vector<std::uint8_t> pixels;
    for (int y = int(box.top()) + 1; y < int(box.bottom()); ++y)
        for (int x = int(box.left()) + 1; x < int(box.right()); ++x)
            for (std::size_t channel = 0; channel < 3; ++channel)
                pixels.push_back(std::uint8_t(frame.rgba.at(
                    (std::size_t(y) * std::size_t(frame.width) + std::size_t(x)) * 4 + channel)));
    return pixels;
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

struct ShippedCards {
    std::vector<CatalogCard> cards;
    std::size_t own;
    kinetra::MenuLayout layout;

    ShippedCards(Vec2 size, std::size_t own_cards,
                 const std::filesystem::path &directory = KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR)
        : cards(catalog_cards(directory)), own(own_cards), layout(size, own_cards + cards.size()) {}

    std::vector<std::vector<std::uint8_t>> pictures(Runtime &runtime, std::size_t page) const {
        const auto idle = SyntheticInput().next_frame();
        const auto theme = kinetra::ui::default_theme();
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(idle, theme, layout.scale, state);
        std::vector<std::vector<std::uint8_t>> boxes;
        each_on(page, [&](std::size_t slot, const CatalogCard &) {
            boxes.push_back(
                pixels_in(runtime, kinetra::ui::picture_card_layout(frame, layout.card(slot)).picture));
        });
        return boxes;
    }
    template <typename PictureOf>
    std::vector<std::vector<std::uint8_t>> drawn(Runtime &runtime, std::size_t page,
                                                 PictureOf picture_of) const {
        const auto idle = SyntheticInput().next_frame();
        const auto theme = kinetra::ui::default_theme();
        kinetra::ui::FrameState state;
        runtime.begin();
        kinetra::ui::Frame frame(idle, theme, layout.scale, state, &runtime);
        each_on(page, [&](std::size_t slot, const CatalogCard &card) {
            kinetra::ui::picture_card(frame, layout.card(slot), picture_of(card), card.name, card.text, {},
                                      false, card.name);
        });
        runtime.end();
        return pictures(runtime, page);
    }
    std::vector<std::vector<std::uint8_t>> painted(Runtime &runtime, std::size_t page) const {
        const auto without = drawn(
            runtime, page, [](const CatalogCard &) { return std::shared_ptr<const kinetra::RgbaImage>{}; });
        auto with = drawn(runtime, page,
                          [](const CatalogCard &card) { return floor_picture(load_blueprint(card.path)); });
        REQUIRE_FALSE(with.empty());
        for (std::size_t i = 0; i < with.size(); ++i)
            REQUIRE((with[i] != without[i]));
        return with;
    }

  private:
    template <typename Visit> void each_on(std::size_t page, Visit visit) const {
        for (std::size_t slot = 0; slot < kinetra::MenuLayout::page_size; ++slot) {
            const std::size_t card = page * kinetra::MenuLayout::page_size + slot;
            if (card >= own && card - own < cards.size())
                visit(slot, cards[card - own]);
        }
    }
};

class FloorDirectory {
  public:
    explicit FloorDirectory(std::string_view name)
        : path_(kinetra_lab::testing::unique_temporary_path("kinetra-i4sim-" + std::string(name))) {
        std::filesystem::create_directories(path_);
    }
    ~FloorDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }
    FloorDirectory(const FloorDirectory &) = delete;
    FloorDirectory &operator=(const FloorDirectory &) = delete;

    const std::filesystem::path &path() const { return path_; }
    void put(std::string_view name, std::string_view shipped) const {
        std::filesystem::copy_file(std::filesystem::path(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR) / shipped,
                                   path_ / name, std::filesystem::copy_options::overwrite_existing);
    }
    void write(std::string_view name, std::string_view text) const {
        std::ofstream(path_ / name, std::ios::binary) << text;
    }
    void remove(std::string_view name) const { REQUIRE(std::filesystem::remove(path_ / name)); }

  private:
    std::filesystem::path path_;
};

void turn_to(BlueprintScreen &screen, std::size_t page, Vec2 size) {
    const Vec2 next = kinetra::MenuLayout(size, kinetra::MenuLayout::page_size + 1).next_page.center();
    for (std::size_t turned = 0; turned < page; ++turned)
        screen.update(SyntheticInput().move_to(next).click().next_frame(), size);
}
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

TEST_CASE("the movers of a paused run are drawn where they stand, and at their start once it is gone") {
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(size.x);
        Simulation run(starting_floor("MY FLOOR 1"), 42);
        run.run();
        for (int i = 0; i < 1000; ++i)
            run.tick();
        const auto held = std::make_shared<const Simulation>(std::move(run));
        Picture picture(int(size.x), int(size.y));
        picture.editor.hold_run(held);
        picture.draw();
        const auto standing = picture.editor.draft().standing().movers;
        const auto starts = picture.editor.draft().recorded().movers;
        const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
        const auto pixel = [&](Vec2 corner) {
            return picture.editor.screen_point(picture.editor.layout(size, GifButton::shown), corner + half);
        };
        std::size_t left = 0;
        for (std::size_t i = 0; i < starts.size(); ++i) {
            CAPTURE(i);
            CHECK(picture.shows(pixel(standing[i].position), mover_color::normal));
            const auto far = [&](const MoverDefinition &mover) {
                return kinetra::distance(mover.position, starts[i].position) > 170;
            };
            if (std::ranges::all_of(standing, far)) {
                ++left;
                CHECK_FALSE(picture.shows(pixel(starts[i].position), mover_color::normal));
            }
        }
        CHECK(left > 0);
        picture.editor.let_run_go();
        picture.draw();
        for (const auto &mover : starts)
            CHECK(picture.shows(pixel(mover.position), mover_color::normal));
    }
}

TEST_CASE("the card of a busy piece draws its warning and words inside the box, at every size") {
    Simulation run(starting_floor("MY FLOOR 1"), 42);
    run.run();
    const auto carrier_of = [](const Simulation &from) {
        const auto &movers = from.fleet().movers;
        return std::ranges::find_if(movers, [](const Mover &mover) { return mover.product.has_value(); }) -
               movers.begin();
    };
    for (int i = 0; i < 1000 || std::size_t(carrier_of(run)) == run.fleet().movers.size(); ++i)
        run.tick();
    const auto held = std::make_shared<const Simulation>(std::move(run));
    const auto colors = i4sim::theme().colors;
    for (const Vec2 size : {Vec2{1280, 720}, Vec2{390, 844}, Vec2{844, 390}, Vec2{320, 568}}) {
        CAPTURE(size.x);
        Picture picture(int(size.x), int(size.y));
        const auto view = [&] { return picture.editor.layout(size, GifButton::shown); };
        const auto box = [&] { return picture.editor.card(view()).value().note; };
        picture.editor.hold_run(held);
        picture.draw();
        picture.click(picture.editor.screen_point(
            view(), held->fleet().movers[std::size_t(carrier_of(*held))].body.position));
        REQUIRE(box().has_value());
        const auto rect = box()->rect;
        const auto inside = kinetra::ui::inset(rect, {4, 4});
        CHECK(ink_in(picture.runtime, inside, colors.warning).pixels > 20);
        const Ink words = ink_in(picture.runtime, inside, colors.text);
        CHECK(words.pixels > 40);
        CHECK(words.right < inside.right() - 1);
        CHECK(words.bottom < inside.bottom());
        CHECK(picture.shows({rect.center().x, rect.top() + 0.5f}, colors.warning));
        picture.editor.let_run_go();
        picture.draw();
        CHECK_FALSE(box().has_value());
        CHECK(ink_in(picture.runtime, inside, colors.warning).pixels == 0);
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

TEST_CASE("a name beside a long note shrinks as far as the note's size, and only then ends in dots") {
    const Color bright = i4sim::theme().colors.bright;
    Picture picture(int(i4sim::testing::phone.x), int(i4sim::testing::phone.y));
    const auto line = picture.layout().name;
    const auto drawn = [&](std::size_t letters) {
        picture.editor.label(
            {std::string(letters, 'M'), "not saved: the file cannot be written", FloorKept::lost});
        picture.draw();
        return ink_in(picture.runtime, line, bright);
    };
    const Ink letter = drawn(1);
    REQUIRE(letter.pixels > 0);
    const float full = letter.bottom - letter.top,
                smallest = full * editor_style::small / editor_style::heading;
    int whole_and_smaller = 0, with_dots = 0;
    for (std::size_t letters = 2; letters <= longest_floor_name; ++letters) {
        CAPTURE(letters);
        const Ink name = drawn(letters);
        REQUIRE(name.pixels > 0);
        const float height = name.bottom - name.top;
        CHECK(height >= smallest - 2);
        if (ends_in_dots(picture.runtime, line, bright)) {
            ++with_dots;
            CHECK(height <= smallest + 2);
        } else {
            CHECK(with_dots == 0);
            whole_and_smaller += height <= full - 2;
        }
    }
    CHECK(whole_and_smaller > 0);
    CHECK(with_dots > 0);
}

TEST_CASE("a floor's panel stays in view under an error, and both go when there is neither") {
    const auto files_with = [] {
        FloorFiles files(std::make_shared<kinetra_lab::MemoryStore>());
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, starting_floor("ANY")));
        return std::pair{std::move(files), std::move(file)};
    };
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        auto [files, file] = files_with();
        Runtime runtime("i4sim panel under an error", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        runtime.set_theme(i4sim::theme());
        BlueprintScreen screen{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};
        screen.refresh(own_cards(files));
        const FloorPanelLayout panel(size, 4);
        const std::string_view error = "This floor cannot run";
        const auto drawn = [&](std::string_view message) {
            for (int i = 0; i < 2; ++i) {
                REQUIRE(runtime.poll(false));
                screen.update(SyntheticInput().next_frame(), size, message);
                screen.draw(runtime, message);
            }
            CHECK(glGetError() == GL_NO_ERROR);
            return std::pair{pixels_in(runtime, panel.rows.back()), pixels_in(runtime, {{0, 0}, size})};
        };
        const auto plain = drawn("");
        REQUIRE(screen.open_floor(file));
        const auto open = drawn("");
        const auto under = drawn(error);
        CHECK(open.first != plain.first);
        CHECK(under.first == open.first);
        CHECK(under.second != open.second);
        CHECK(screen.panel_open());
        CHECK(drawn("").second == open.second);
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

TEST_CASE("EDIT is drawn in a run, and the line about the paused run in the editor, at both sizes") {
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim edit a run", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        i4sim::testing::Screen screen(size);
        const auto draw = [&] {
            for (int i = 0; i < 2; ++i) {
                REQUIRE(runtime.poll(false));
                screen.frames(1);
                screen.session->render(runtime);
            }
            CHECK(glGetError() == GL_NO_ERROR);
        };
        const auto shown_in = [&](std::string_view card, Color color) {
            const auto rect = kinetra_lab::testing::rect_of(*screen.session, card);
            CAPTURE(card);
            REQUIRE(rect.has_value());
            for (float y = rect->top(); y < rect->bottom(); ++y)
                for (float x = rect->left(); x < rect->right(); ++x)
                    if (shows_color(runtime, {x, y}, color))
                        return true;
            return false;
        };
        const auto &colors = i4sim::theme().colors;
        screen.open_editor();
        screen.click("i4sim.editor.run");
        screen.frames(20);
        screen.input.move_to({size.x / 2, size.y / 2});
        draw();
        CHECK_FALSE(shown_in("i4sim.hud.edit", colors.accent));
        screen.input.move_to(kinetra_lab::testing::rect_of(*screen.session, "i4sim.hud.edit")->center());
        draw();
        CHECK(shown_in("i4sim.hud.edit", colors.accent));
        screen.click("i4sim.hud.edit");
        draw();
        CHECK(shown_in("i4sim.editor.paused", colors.on));
        CHECK(shown_in("i4sim.editor.paused", colors.surface));
        CHECK(shown_in("i4sim.editor.continue", colors.accent));
        CHECK(shown_in("i4sim.editor.from_start", colors.bright));
        CHECK_FALSE(shown_in("i4sim.editor.from_start", colors.accent));
    }
}

TEST_CASE("at 320 wide EDIT is drawn whole in a run, and the toolbar's words fit their buttons") {
    constexpr int width = 320, height = 568;
    for (const auto gif : {GifButton::shown, GifButton::hidden}) {
        CAPTURE(int(gif));
        Runtime runtime("i4sim edit at 320", width, height);
        runtime.reader().read_back(true);
        i4sim::testing::Screen screen({float(width), float(height)});
        if (gif == GifButton::hidden)
            screen.memory->gif.reset();
        screen.session =
            create_session(42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR,
                           std::filesystem::path(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR) / "1680x960+.json", true,
                           200, screen.memory);
        screen.frames(20);
        const auto draw = [&] {
            for (int i = 0; i < 2; ++i) {
                REQUIRE(runtime.poll(false));
                screen.frames(1);
                screen.session->render(runtime);
            }
            CHECK(glGetError() == GL_NO_ERROR);
        };
        const auto toolbar = run_toolbar(gif, float(width));
        draw();
        const auto away = pixels_in(runtime, toolbar.edit);
        screen.input.move_to(toolbar.edit.center());
        draw();
        CHECK(pixels_in(runtime, toolbar.edit) != away);
        const auto &accent = i4sim::theme().colors.accent;
        const float middle = std::floor(toolbar.edit.center().y);
        CHECK(shows_color(runtime, {toolbar.edit.left(), middle}, accent));
        CHECK(shows_color(runtime, {toolbar.edit.right() - 1, middle}, accent));
        const auto fits = [&](const kinetra::ui::Rect &button, std::string_view text) {
            CAPTURE(text);
            CHECK(kinetra::ui::drawn_text_width(runtime, kinetra::ui::overlay_theme(runtime),
                                                kinetra::ui::TextRole::body, text) <= button.size.x - 4);
        };
        fits(toolbar.report, "REPORT");
        fits(toolbar.compare, "COMPARE");
        fits(toolbar.edit, "EDIT");
    }
}

TEST_CASE("the line in the editor gives the time of the run that EDIT paused, counted from its restart") {
    constexpr double ticks_per_second = 200;
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        std::vector<std::uint8_t> line, run;
        double seconds = 0;
        {
            Runtime runtime("i4sim stopped at", int(size.x), int(size.y));
            runtime.reader().read_back(true);
            i4sim::testing::Screen screen(size);
            kinetra::Log log{kinetra::LogLevel::info};
            screen.session->run_every_due_tick();
            screen.session->attach_log(&log);
            screen.open_editor();
            screen.click("i4sim.editor.run");
            screen.frames(60 * 4);
            screen.input.tap(kinetra::Key::r);
            screen.frames();
            screen.click("i4sim.hud.run");
            screen.frames(60 * 2 + 30);
            screen.input.tap(kinetra::Key::space);
            screen.frames();
            REQUIRE(screen.session->status() == "MY FLOOR 1 | PAUSED");
            seconds = double(log.time().tick) / ticks_per_second;
            screen.click("i4sim.hud.edit");
            REQUIRE(screen.editing());
            screen.input.move_to({size.x / 2, size.y / 2});
            for (int i = 0; i < 2; ++i) {
                REQUIRE(runtime.poll(false));
                screen.frames(1);
                screen.session->render(runtime);
            }
            const auto place = [&](std::string_view card) {
                const auto rect = kinetra_lab::testing::rect_of(*screen.session, card);
                REQUIRE(rect.has_value());
                return *rect;
            };
            line = pixels_in(runtime, place("i4sim.editor.paused"));
            run = pixels_in(runtime, place("i4sim.editor.continue"));
            screen.session->attach_log(nullptr);
        }
        CAPTURE(seconds);
        REQUIRE(seconds > 2);
        REQUIRE(seconds < 3);
        const auto drawn_at = [&](double at) {
            Picture picture(int(size.x), int(size.y));
            picture.editor.label({"MY FLOOR 1", "saved at your first change", FloorKept::untouched});
            Simulation held(starting_floor("MY FLOOR 1"), 42);
            held.run();
            while (held.time() < at)
                held.tick();
            picture.editor.hold_run(std::make_shared<const Simulation>(std::move(held)));
            picture.draw();
            const auto layout = picture.editor.layout(size, GifButton::shown);
            return std::pair{pixels_in(picture.runtime, layout.run_line.value()),
                             pixels_in(picture.runtime, layout.run)};
        };
        const auto [same_line, same_run] = drawn_at(seconds);
        CHECK(line == same_line);
        CHECK(run == same_run);
        CHECK_FALSE(line == drawn_at(seconds + 1).first);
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
        const auto page = std::make_shared<i4sim::testing::Page>();
        i4sim::testing::Screen screen(size, store, page);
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
        const FloorPanelLayout panel(size, 5);
        for (const Color color : pieces)
            CHECK(shown_in(panel.picture, color));
        CHECK(shown_in(panel.rows[0], i4sim::theme().colors.accent));
        CHECK_FALSE(shown_in(panel.rows[1], i4sim::theme().colors.accent));
        const auto &colors = i4sim::theme().colors;
        CHECK(shown_in(panel.rows[4], colors.danger));
        CHECK_FALSE(shown_in(panel.rows[3], colors.danger));
        CHECK_FALSE(shown_in(panel.rows[3], colors.warning));
        screen.click("i4sim.floor.save_file");
        draw();
        CHECK(shown_in(panel.rows[3], colors.text));
        CHECK_FALSE(shown_in(panel.rows[3], colors.warning));
        page->refuses = true;
        screen.click("i4sim.floor.save_file");
        draw();
        CHECK(shown_in(panel.rows[3], colors.warning));
        CHECK_FALSE(shown_in(panel.rows[4], colors.warning));
        FloorPanelLayout asked = panel;
        asked.ask();
        screen.click("i4sim.floor.delete");
        draw();
        CHECK(shown_in(asked.question, colors.bright));
        CHECK(shown_in(panel.rows[3], colors.danger));
        CHECK_FALSE(shown_in(panel.rows[4], colors.danger));
        CHECK(shown_in(panel.rows[4], colors.accent));
        store->fault = i4sim::testing::FailingStore::Fault::throws;
        screen.click("i4sim.floor.delete_it");
        draw();
        CHECK(shown_in(panel.rows[4], colors.danger));
        CHECK(shown_in(panel.rows[4], colors.warning));
    }
}

TEST_CASE(
    "RENAME of a floor from the file dialog needs a keyboard at once when you opened it with a finger") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        const Vec2 size = i4sim::testing::phone;
        Runtime runtime("i4sim opened by touch", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        const auto page = std::make_shared<i4sim::testing::Page>();
        i4sim::testing::Screen screen(size, std::make_shared<i4sim::testing::FailingStore>(), page);
        screen.touch = touch;
        screen.click("i4sim.screen.open_file");
        if (page->wanted.empty())
            screen.click("i4sim.screen.open_file");
        REQUIRE(page->wanted.size() == 1);
        page->pick = {kinetra_lab::TakenIn::State::chosen, "friend.json",
                      format_blueprint(starting_floor("FRIEND"))};
        for (int i = 0; i < 2; ++i) {
            REQUIRE(runtime.poll(false));
            screen.frames(1);
            screen.session->render(runtime);
        }
        REQUIRE(kinetra_lab::testing::shows(*screen.session, "i4sim.floor.rename"));
        const auto row = FloorPanelLayout(size, 5).rows[2];
        bool bright = false;
        for (float y = row.top(); y < row.bottom(); ++y)
            for (float x = row.left(); x < row.right(); ++x)
                bright = bright || shows_color(runtime, {x, y}, i4sim::theme().colors.bright);
        CHECK(bright != touch);
    }
}

TEST_CASE(
    "the first draw of the blueprint screen shows each shipped floor's own picture, on every page (#1638)") {
    const auto shipped = catalog_cards(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR);
    REQUIRE(shipped.size() > kinetra::MenuLayout::page_size);
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim first draw", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        runtime.set_theme(i4sim::theme());
        const ShippedCards expected(size, 2);
        for (std::size_t page = 0; page < expected.layout.pages; ++page) {
            CAPTURE(page);
            FloorFiles files(std::make_shared<kinetra_lab::MemoryStore>());
            BlueprintScreen screen{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};
            screen.refresh(own_cards(files));
            turn_to(screen, page, size);
            screen.draw(runtime, "");
            const auto drawn = expected.pictures(runtime, page);
            CHECK((drawn == expected.painted(runtime, page)));
            screen.renew(own_cards(files));
            screen.draw(runtime, "");
            CHECK((expected.pictures(runtime, page) == drawn));
        }
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE(
    "a blueprint screen's first draw keeps its page, its open panel, the error over it and a later grown "
    "card (#1638)") {
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim first draw keeps", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        runtime.set_theme(i4sim::theme());
        FloorFiles files(std::make_shared<kinetra_lab::MemoryStore>());
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, starting_floor("ANY")));
        const auto fresh = [&] {
            auto screen = std::make_unique<BlueprintScreen>(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR);
            screen->refresh(own_cards(files));
            return screen;
        };
        const auto drawn = [&](BlueprintScreen &screen, std::string_view message) {
            screen.draw(runtime, message);
            return pixels_in(runtime, {{0, 0}, size});
        };
        for (const bool panel : {false, true})
            for (const std::string_view message : {"", "This floor cannot run"}) {
                CAPTURE(panel);
                CAPTURE(message);
                const auto early = fresh(), late = fresh();
                const auto start = drawn(*early, "");
                for (auto *screen : {early.get(), late.get()}) {
                    turn_to(*screen, 1, size);
                    if (panel)
                        REQUIRE(screen->open_floor(file));
                    screen->update(SyntheticInput().next_frame(), size, message);
                }
                const auto wanted = drawn(*early, message);
                CHECK((wanted != start));
                CHECK((drawn(*late, message) == wanted));
                CHECK(late->panel_open() == panel);
            }
        const auto screen = fresh();
        const ShippedCards shipped(size, 3);
        const kinetra::ui::Rect card = shipped.layout.card(3);
        const auto idle = SyntheticInput().next_frame();
        const auto theme = kinetra::ui::default_theme();
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(idle, theme, shipped.layout.scale, state);
        const auto panel =
            kinetra::ui::card_overlay_layout(frame, card, size, shipped.cards.front().text).panel;
        const kinetra::ui::Rect above{panel.corner, {panel.size.x, card.top() - panel.top() - 2}};
        REQUIRE(above.size.y > 4);
        const auto above_card = [&] {
            drawn(*screen, "");
            return pixels_in(runtime, above);
        };
        const auto plain = above_card();
        screen->update(SyntheticInput().next_frame(), size);
        screen->update(SyntheticInput().move_to(card.center()).next_frame(), size);
        const auto grown = above_card();
        CHECK((grown != plain));
        CHECK((above_card() == grown));
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("the first frame of the blueprint screen after a run shows the shipped floors' pictures (#1638)") {
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim left run", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        i4sim::testing::Screen screen(size);
        const std::filesystem::path directory = KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR;
        screen.session =
            create_session(42, directory, directory / "1680x960+.json", true, 200, screen.memory);
        const auto frame = [&] {
            REQUIRE(runtime.poll(false));
            screen.frames(1);
            screen.session->render(runtime);
        };
        for (int i = 0; i < 3; ++i)
            frame();
        REQUIRE(screen.session->status().ends_with(" | RUNNING"));
        screen.input.tap(kinetra::Key::control);
        for (int i = 0; i < 3; ++i)
            frame();
        const auto leave = kinetra_lab::testing::rect_of(*screen.session, "i4sim.settings.blueprints");
        REQUIRE(leave.has_value());
        screen.input.move_to(leave->center()).click();
        for (int i = 0; i < 5 && screen.session->status() != "Loadscreen"; ++i)
            frame();
        REQUIRE(screen.session->status() == "Loadscreen");
        const ShippedCards expected(size, 2);
        const auto drawn = expected.pictures(runtime, 0);
        CHECK((drawn == expected.painted(runtime, 0)));
        screen.input.move_to(expected.layout.next_page.center()).click();
        for (int i = 0; i < 2; ++i)
            frame();
        const auto next = expected.pictures(runtime, 1);
        CHECK((next == expected.painted(runtime, 1)));
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("a shipped floor's picture shows its file at the first draw, and stays until the next refresh "
          "(#1638)") {
    const Vec2 size = i4sim::testing::desktop;
    Runtime runtime("i4sim picture's moment", int(size.x), int(size.y));
    runtime.reader().read_back(true);
    runtime.set_theme(i4sim::theme());
    const FloorDirectory floors("picture-moment");
    const auto small = [&] { floors.put("floor.json", "1680x960+.json"); };
    const auto large = [&] { floors.put("floor.json", "3840x2400.json"); };
    small();
    const ShippedCards shipped(size, 2, floors.path());
    const auto small_picture = shipped.painted(runtime, 0);
    large();
    const auto large_picture = shipped.painted(runtime, 0);
    REQUIRE(small_picture != large_picture);

    FloorFiles files(std::make_shared<kinetra_lab::MemoryStore>());
    BlueprintScreen screen{floors.path()};
    const auto drawn = [&] {
        screen.draw(runtime, "");
        return shipped.pictures(runtime, 0);
    };
    small();
    screen.refresh(own_cards(files));
    large();
    CHECK((drawn() == large_picture));
    small();
    CHECK((drawn() == large_picture));
    screen.renew(own_cards(files));
    CHECK((drawn() == large_picture));
    screen.refresh(own_cards(files));
    CHECK((drawn() == small_picture));
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("a shipped floor that cannot be read has no picture at the first draw, and the other cards keep "
          "theirs (#1638)") {
    for (const Vec2 size : {i4sim::testing::desktop, i4sim::testing::phone}) {
        CAPTURE(size.x);
        Runtime runtime("i4sim unreadable floor", int(size.x), int(size.y));
        runtime.reader().read_back(true);
        runtime.set_theme(i4sim::theme());
        const FloorDirectory floors("unreadable-floor");
        floors.write("a.json", "{ \"name\": ");
        floors.put("b.json", "1680x960+.json");
        floors.put("c.json", "3840x2400.json");
        const ShippedCards shipped(size, 2, floors.path());
        REQUIRE(shipped.layout.pages == 2);

        FloorFiles files(std::make_shared<kinetra_lab::MemoryStore>());
        BlueprintScreen first{floors.path()}, second{floors.path()};
        first.refresh(own_cards(files));
        second.refresh(own_cards(files));
        turn_to(second, 1, size);
        floors.remove("b.json");
        REQUIRE_NOTHROW(first.draw(runtime, ""));
        auto drawn = shipped.pictures(runtime, 0);
        REQUIRE(drawn.size() == 2);
        REQUIRE_NOTHROW(second.draw(runtime, ""));
        std::ranges::copy(shipped.pictures(runtime, 1), std::back_inserter(drawn));
        const auto only_c = [](const CatalogCard &card) {
            return card.name == "c" ? floor_picture(load_blueprint(card.path)) : nullptr;
        };
        auto wanted = shipped.drawn(runtime, 0, only_c);
        std::ranges::copy(shipped.drawn(runtime, 1, only_c), std::back_inserter(wanted));
        REQUIRE(drawn.size() == 3);
        REQUIRE(wanted.size() == 3);
        for (std::size_t card = 0; card < drawn.size(); ++card) {
            CAPTURE(card);
            CHECK((drawn[card] == wanted[card]));
        }

        const auto press = [&](std::size_t slot) {
            return first.update(
                SyntheticInput().move_to(shipped.layout.card(slot).center()).click().next_frame(), size);
        };
        const auto unreadable = press(2);
        CHECK(unreadable.action == ScreenAction::load);
        CHECK(unreadable.blueprint == floors.path() / "a.json");
        CHECK_FALSE(first.panel_open());
        turn_to(first, 1, size);
        CHECK(press(0).action == ScreenAction::none);
        CHECK(first.panel_open());
        CHECK(glGetError() == GL_NO_ERROR);
    }
}

TEST_CASE("your floors that change before the first draw leave each shipped floor its own picture (#1638)") {
    const Vec2 size = i4sim::testing::desktop;
    Runtime runtime("i4sim floors before the first draw", int(size.x), int(size.y));
    runtime.reader().read_back(true);
    runtime.set_theme(i4sim::theme());
    FloorFiles files(std::make_shared<kinetra_lab::MemoryStore>());
    const auto keep = [&] {
        auto file = files.fresh(starting_floor("ANY"));
        REQUIRE(files.save(file, starting_floor("ANY")));
        return file;
    };
    const auto first = keep();
    BlueprintScreen screen{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};
    const auto check = [&](std::size_t own) {
        const ShippedCards shipped(size, own);
        for (std::size_t page = 0; page < shipped.layout.pages; ++page) {
            CAPTURE(page);
            screen.refresh(own_cards(files));
            screen.renew(own_cards(files));
            turn_to(screen, page, size);
            screen.draw(runtime, "");
            const auto drawn = shipped.pictures(runtime, page);
            CHECK((drawn == shipped.painted(runtime, page)));
        }
    };
    check(3);

    BlueprintScreen further{KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR};
    screen.refresh(own_cards(files));
    further.refresh(own_cards(files));
    keep();
    keep();
    screen.renew(own_cards(files));
    further.renew(own_cards(files));
    turn_to(screen, 1, size);
    screen.draw(runtime, "");
    const ShippedCards more(size, 5);
    const auto with_more = more.pictures(runtime, 1);
    CHECK((with_more == more.painted(runtime, 1)));
    turn_to(further, 2, size);
    further.draw(runtime, "");
    const auto with_more_further = more.pictures(runtime, 2);
    CHECK((with_more_further == more.painted(runtime, 2)));

    screen.refresh(own_cards(files));
    REQUIRE(screen.open_floor(first));
    REQUIRE_FALSE(files.remove(first).has_value());
    screen.removed(own_cards(files));
    screen.draw(runtime, "");
    const ShippedCards fewer(size, 4);
    const auto with_fewer = fewer.pictures(runtime, 1);
    CHECK((with_fewer == fewer.painted(runtime, 1)));
    CHECK(glGetError() == GL_NO_ERROR);
}

TEST_CASE("floors found again after a failed search show their pictures in the first frame (#1638)") {
    const Vec2 size = i4sim::testing::desktop;
    Runtime runtime("i4sim floors found again", int(size.x), int(size.y));
    runtime.reader().read_back(true);
    const FloorDirectory floors("found-again");
    i4sim::testing::Screen screen(size);
    screen.session = create_session(42, floors.path(), std::nullopt, true, 200, screen.memory);
    screen.frames(1);
    screen.session->render(runtime);
    REQUIRE(screen.session->status() != "Loadscreen");
    floors.put("a.json", "1680x960+.json");
    floors.put("b.json", "3840x2400.json");
    screen.input.tap(kinetra::Key::enter);
    screen.frames(1);
    REQUIRE(screen.session->status() == "Loadscreen");
    screen.session->render(runtime);
    const ShippedCards shipped(size, 2, floors.path());
    const auto drawn = shipped.pictures(runtime, 0);
    CHECK((drawn == shipped.painted(runtime, 0)));
    CHECK(glGetError() == GL_NO_ERROR);
}
