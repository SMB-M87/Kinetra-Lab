#include "dotio/application.h"
#include "dotio/presentation/replay_studio.h"
#include "dotio/presentation/theme.h"
#include "dotio/replay.h"
#include "dotio/zoom.h"

#include "../src/cards.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra::ui::Rect;

constexpr double frame_seconds = 1.0 / 60;
constexpr std::array<Vec2, 5> screens{{{390, 844}, {844, 390}, {360, 640}, {1280, 800}, {1024, 600}}};

enum Button : std::size_t { back, step_back, play, step, speed, follow, debug, download, button_count };

dotio::OpenedReplay kept_replay() {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v1-seed-42.txt");
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    auto opening = dotio::open_replay(text.str());
    REQUIRE(opening.replay);
    return std::move(*opening.replay);
}

struct Desk {
    dotio::ReplayStudio studio{kept_replay()};
    SyntheticInput input;
    kinetra::Camera2D camera;
    kinetra::ui::FrameState state;
    kinetra::ui::Theme theme{dotio::theme()};
    kinetra::ui::ExplainRegistry explained;
    dotio::StudioChoice choice{};

    explicit Desk(Vec2 viewport) {
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        run(30);
    }
    void run(int frames = 1) {
        for (int frame = 0; frame < frames; ++frame) {
            const auto now = input.next_frame();
            studio.advance(frame_seconds, now, camera);
            kinetra::ui::Frame ui(now, theme, kinetra::DebugMenu::scale(camera.viewport), state);
            choice = studio.frame(ui, {{0, 0}, camera.viewport}, false);
            explained = ui.explained();
        }
    }
    std::vector<Rect> rects(std::string_view card) const {
        std::vector<Rect> found;
        for (const auto &entry : explained.entries())
            if (entry.card == card)
                found.push_back(entry.rect);
        return found;
    }
    Rect button(Button which) const {
        const auto found = rects(dotio::studio_card);
        REQUIRE(found.size() == button_count + 1);
        return found[1 + which];
    }
    Rect bar() const {
        const auto found = rects(dotio::studio_bar_card);
        REQUIRE(found.size() == 1);
        return found.front();
    }
    Rect row(std::string_view card) const {
        const auto found = rects(card);
        REQUIRE_MESSAGE(!found.empty(), "no row with the card ", card);
        return found.back();
    }
    void tap(Vec2 at) {
        input.touch_tap(1, at);
        run();
        run();
    }
    void drag(Vec2 from, Vec2 to) {
        input.touch_down(1, from);
        run();
        for (int part = 1; part <= 10; ++part) {
            input.touch_move(1, from + (to - from) * (float(part) / 10));
            run();
        }
        input.touch_up(1);
        run();
    }
    void pinch(Vec2 center, float from, float to) {
        input.touch_down(1, center - Vec2{from, 0});
        input.touch_down(2, center + Vec2{from, 0});
        run();
        for (int part = 1; part <= 10; ++part) {
            const float reach = from + (to - from) * float(part) / 10;
            input.touch_move(1, center - Vec2{reach, 0});
            input.touch_move(2, center + Vec2{reach, 0});
            run();
        }
        input.touch_up(1);
        input.touch_up(2);
        run();
    }
    Vec2 player() { return dotio::to_world(studio.player().shown().simulation().get_player().body.position); }
    Vec2 camera_in_maze() {
        return dotio::from_world(camera.position) + studio.player().shown().simulation().world_offset();
    }
    bool on_player() { return kinetra::length(camera.position - player()) < 0.01f; }
};

bool inside(Rect inner, Vec2 viewport) {
    return inner.left() >= 0 && inner.top() >= 0 && inner.right() <= viewport.x &&
           inner.bottom() <= viewport.y;
}

bool overlap(Rect a, Rect b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}
}

TEST_CASE("a pinch zooms a replay in and out and keeps following you (#1171)") {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Desk desk(size);
        const Vec2 middle{size.x / 2, size.y * 0.45f};
        CHECK(desk.camera.pixels_per_unit == dotio::initial_zoom);
        desk.pinch(middle, 150, 30);
        const float out = desk.camera.pixels_per_unit;
        CHECK(out < dotio::initial_zoom);
        CHECK(desk.studio.following());
        desk.run(20);
        CHECK_MESSAGE(desk.camera.pixels_per_unit == out, "the zoom stays while the run plays on");
        CHECK(desk.on_player());
        for (int again = 0; again < 8; ++again)
            desk.pinch(middle, 150, 30);
        CHECK(desk.camera.pixels_per_unit == dotio::debug_zoom_limits.minimum);
        desk.pinch(middle, 30, 150);
        CHECK(desk.camera.pixels_per_unit > dotio::debug_zoom_limits.minimum);
    }
}

TEST_CASE("the wheel zooms a replay, but not over its bar or its debug panel (#1171)") {
    Desk desk({1280, 800});
    desk.input.move_to({640, 300}).scroll(-3);
    desk.run();
    const float out = desk.camera.pixels_per_unit;
    CHECK(out < dotio::initial_zoom);
    desk.input.move_to(desk.bar().center()).scroll(-3);
    desk.run();
    CHECK(desk.camera.pixels_per_unit == out);
    desk.tap(desk.button(debug).center());
    desk.input.move_to(desk.row("dotio.replay.zoom").center()).scroll(-3);
    desk.run();
    CHECK(desk.camera.pixels_per_unit == out);
}

TEST_CASE("a drag frees the replay's camera, which then stays in its place, and FOLLOW returns (#1171)") {
    for (const bool touch : {true, false}) {
        CAPTURE(touch);
        Desk desk({390, 844});
        const Vec2 from{200, 400}, to{120, 330};
        const Vec2 before = desk.camera.position;
        if (touch) {
            desk.drag(from, to);
        } else {
            desk.input.move_to(from).press_button(MouseButton::left);
            desk.run();
            desk.input.move_to(to);
            desk.run(2);
            desk.input.release_button(MouseButton::left);
            desk.run();
        }
        CHECK_FALSE(desk.studio.following());
        CHECK_MESSAGE(desk.camera.position.x > before.x, "the maze follows the finger to the left");
        CHECK_MESSAGE(desk.camera.position.y < before.y, "and up");
        const Vec2 place = desk.camera_in_maze();
        const Vec2 player = desk.player();
        desk.run(60);
        REQUIRE(desk.player() != player);
        CHECK(kinetra::length(desk.camera_in_maze() - place) < 0.5f);
        desk.tap(desk.button(follow).center());
        CHECK(desk.studio.following());
        CHECK(desk.on_player());
        CHECK(desk.camera.pixels_per_unit == dotio::initial_zoom);
    }
}

TEST_CASE("the finger that stays after a pinch does not take the replay's camera away from you (#1171)") {
    Desk desk({390, 844});
    desk.input.touch_down(1, {100, 400});
    desk.input.touch_down(2, {300, 400});
    desk.run();
    desk.input.touch_move(1, {150, 400});
    desk.run();
    desk.input.touch_up(2);
    desk.run();
    desk.input.touch_move(1, {220, 450});
    desk.run(2);
    CHECK(desk.studio.following());
    CHECK(desk.on_player());
}

TEST_CASE("a drag on the replay's bar seeks and moves no camera (#1171)") {
    Desk desk({390, 844});
    desk.tap(desk.button(play).center());
    const Rect bar = desk.bar();
    const auto before = desk.studio.player().tick();
    desk.drag({bar.left() + bar.size.x * 0.3f, bar.center().y},
              {bar.left() + bar.size.x * 0.6f, bar.center().y - 60});
    desk.run(5);
    CHECK(desk.studio.player().tick() > before);
    CHECK(desk.studio.following());
    CHECK(desk.on_player());
}

TEST_CASE("a tap and a mouse press on the replay's bar jump to that moment (#1171)") {
    for (const bool touch : {true, false}) {
        CAPTURE(touch);
        Desk desk({390, 844});
        desk.tap(desk.button(play).center());
        const auto &replay = desk.studio.player().replay();
        const Rect bar = desk.bar();
        const Vec2 half = bar.center();
        if (touch)
            desk.tap(half);
        else
            desk.input.move_to(half).press_button(MouseButton::left);
        desk.run();
        if (!touch)
            desk.input.release_button(MouseButton::left);
        desk.run(5);
        const auto middle = replay.first_tick + (replay.last_tick - replay.first_tick) / 2;
        CHECK(desk.studio.player().tick() >= middle);
        CHECK(desk.studio.player().tick() <= middle + 3);
    }
}

TEST_CASE("DEBUG opens the replay's panel, whose rows a tap reaches on every screen (#1171)") {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Desk desk(size);
        CHECK(desk.rects(dotio::studio_debug_card).empty());
        CHECK_FALSE(desk.studio.player().shown().debug);
        desk.tap(desk.button(debug).center());
        REQUIRE(desk.studio.debug_open());
        CHECK(desk.studio.player().shown().debug);
        CHECK(inside(desk.rects(dotio::studio_debug_card).front(), size));

        desk.tap(desk.row("dotio.replay.frame_scene").center());
        desk.run();
        CHECK(desk.camera.pixels_per_unit < dotio::initial_zoom / 5);
        CHECK(desk.on_player());

        const float framed = desk.camera.pixels_per_unit;
        const Rect zoom = desk.row("dotio.replay.zoom");
        desk.tap({zoom.left() +
                      zoom.size.x * (kinetra::DebugMenu::increase_left + 4) / kinetra::DebugMenu::panel_width,
                  zoom.center().y});
        desk.run();
        CHECK(desk.camera.pixels_per_unit > framed);

        desk.tap(desk.row("dotio.replay.ghost_camera").center());
        CHECK_FALSE(desk.studio.following());

        desk.tap(desk.row("dotio.menu.layers").center());
        const bool velocity = desk.studio.player().shown().layers.selected(dotio::Layer::velocity);
        desk.tap(desk.row("dotio.layer.velocity").center());
        CHECK(desk.studio.player().shown().layers.selected(dotio::Layer::velocity) != velocity);

        desk.tap(desk.button(debug).center());
        CHECK_FALSE(desk.studio.debug_open());
        CHECK_MESSAGE(desk.studio.player().shown().debug, "the layers stay when the panel closes");
    }
}

TEST_CASE("with every layer's row open the replay's panel leaves its bar and buttons free (#1171)") {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Desk desk(size);
        desk.tap(desk.button(debug).center());
        desk.tap(desk.row("dotio.menu.layers").center());
        for (const auto *part : {"dotio.layer.forces", "dotio.layer.aids"})
            desk.tap(desk.row(part).center());
        const auto rows = desk.studio.debug_entries();
        CHECK(rows.size() == dotio::layer_count + 2);
        const Rect panel = desk.rects(dotio::studio_debug_card).front();
        CHECK(inside(panel, size));
        CHECK_FALSE(overlap(panel, desk.bar()));
        for (std::size_t each = 0; each < button_count; ++each)
            CHECK_FALSE(overlap(panel, desk.button(static_cast<Button>(each))));
    }
}

TEST_CASE("the replay's buttons hold their text and stand apart on every screen (#1171)") {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        for (const bool open : {false, true}) {
            CAPTURE(open);
            Desk desk(size);
            if (open)
                desk.tap(desk.button(debug).center());
            const float scale = kinetra::DebugMenu::scale(size);
            const float widest =
                kinetra::ui::text_width(desk.theme, kinetra::ui::TextRole::body, "DOWNLOAD") * scale;
            for (std::size_t each = 0; each < button_count; ++each) {
                const Rect button = desk.button(static_cast<Button>(each));
                CHECK(inside(button, size));
                CHECK(button.size.x >= widest);
                CHECK_FALSE(overlap(button, desk.bar()));
                for (std::size_t other = 0; other < each; ++other)
                    CHECK_FALSE(overlap(button, desk.button(static_cast<Button>(other))));
            }
        }
    }
}

TEST_CASE("FRAME SCENE shows the whole area in which the run's enemies move (#1171)") {
    Desk desk({1280, 800});
    desk.tap(desk.button(debug).center());
    desk.tap(desk.row("dotio.replay.frame_scene").center());
    desk.run();
    const auto view = desk.studio.player().recorded_view();
    REQUIRE(view.x > 0);
    auto &world = desk.studio.player().shown().simulation();
    const Vec2 edge = world.get_player().body.position + view * dotio::Application::active_view;
    const Vec2 at = desk.camera.world_to_screen(dotio::to_world(edge));
    CHECK(at.x <= 1280.5f);
    CHECK(at.y <= 800.5f);
}

TEST_CASE(
    "every row of the replay's panel has a card and an id of its own, and none tunes the game (#1171)") {
    const kinetra::ui::CardCatalog cards{dotio::dotio_cards()};
    Desk desk({1280, 800});
    for (const auto *section : {"VIEW", "LAYERS"}) {
        CAPTURE(section);
        for (auto &entry : desk.studio.debug_entries())
            if (entry.label == section && !entry.active())
                entry.action();
        const auto rows = desk.studio.debug_entries();
        CHECK(rows.size() > 2);
        CHECK(kinetra::duplicate_debug_ids(rows).empty());
        for (const auto &entry : rows) {
            CAPTURE(entry.label);
            CHECK(cards.find(entry.card));
            CHECK(kinetra::debug_id_valid(entry.id));
            for (const auto *tuning : {"ENEMIES", "SPAWNING", "SYSTEMS", "INVULNERABLE", "UPS"})
                CHECK(entry.label != tuning);
        }
    }
}

TEST_CASE("Shift+Ctrl opens the replay's panel, and DEBUG VIEW takes the layers away (#1171)") {
    Desk desk({1280, 800});
    desk.input.press(Key::control).press(Key::shift);
    desk.run();
    desk.input.release(Key::control).release(Key::shift);
    desk.run();
    REQUIRE(desk.studio.debug_open());
    desk.tap(desk.row("dotio.replay.debug_view").center());
    CHECK_FALSE(desk.studio.player().shown().debug);
    CHECK(desk.studio.debug_open());
}
