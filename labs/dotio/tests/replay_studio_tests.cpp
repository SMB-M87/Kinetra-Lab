#include "dotio/application.h"
#include "dotio/presentation/replay_studio.h"
#include "dotio/presentation/theme.h"
#include "dotio/replay.h"
#include "dotio/zoom.h"
#include "kinetra_lab/testing/scene_views.h"

#include "../src/cards.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/theme.h>
#include <kinetra/view/view_switch.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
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

std::string kept_text() {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v1-seed-42.txt");
    REQUIRE(in);
    std::ostringstream text;
    text << in.rdbuf();
    return std::move(text).str();
}

dotio::OpenedReplay kept_replay() {
    auto opening = dotio::open_replay(kept_text());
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
    float density{1};
    kinetra::SceneView view;
    std::optional<kinetra::SceneView> settled;

    explicit Desk(Vec2 viewport, float pixel_density = 1, kinetra::SceneView scene = {})
        : density(pixel_density), view(scene) {
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        run(30);
    }
    void run(int frames = 1) {
        for (int frame = 0; frame < frames; ++frame) {
            auto now = input.next_frame();
            now.density = density;
            studio.advance(frame_seconds, now, camera, view, settled);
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

TEST_CASE("a pinch zooms a replay in and out and keeps following you (#1171)" * doctest::test_suite("long")) {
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
        const float widest = desk.camera.pixels_per_unit;
        CHECK(widest <= dotio::debug_zoom_limits.minimum);
        desk.pinch(middle, 150, 30);
        CHECK_MESSAGE(desk.camera.pixels_per_unit == widest, "the zoom stops at its limit");
        desk.pinch(middle, 30, 150);
        CHECK(desk.camera.pixels_per_unit > widest);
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

TEST_CASE("the replay's bar shows the moment under a held or dragged press on every frame (#1171)" *
          doctest::test_suite("long")) {
    for (const bool playing : {true, false})
        for (const bool touch : {true, false}) {
            CAPTURE(playing);
            CAPTURE(touch);
            Desk desk({390, 844});
            if (!playing)
                desk.tap(desk.button(play).center());
            const auto &replay = desk.studio.player().replay();
            const Rect bar = desk.bar();
            const auto place = [&](float share) {
                return Vec2{bar.left() + bar.size.x * share, bar.center().y};
            };
            const auto shows = [&](float share) {
                CAPTURE(share);
                const auto wanted =
                    replay.first_tick + std::uint64_t(share * float(replay.last_tick - replay.first_tick));
                CHECK(desk.studio.player().tick() + 1 >= wanted);
                CHECK(desk.studio.player().tick() <= wanted + 3);
            };
            desk.input.move_to(place(0.9f));
            if (touch)
                desk.input.touch_down(1, place(0.9f));
            else
                desk.input.press_button(MouseButton::left);
            desk.run(2);
            for (int frame = 0; frame < 20; ++frame) {
                shows(0.9f);
                desk.run();
            }
            float before = 0.9f;
            for (const float share : {0.8f, 0.6f, 0.4f, 0.2f, 0.5f, 0.3f}) {
                if (touch)
                    desk.input.touch_move(1, place(share));
                else
                    desk.input.move_to(place(share));
                desk.run();
                shows(before);
                for (int frame = 0; frame < 5; ++frame) {
                    desk.run();
                    shows(share);
                }
                before = share;
            }
            if (touch)
                desk.input.touch_up(1);
            else
                desk.input.release_button(MouseButton::left);
            const auto held = desk.studio.player().tick();
            desk.run(30);
            CHECK(desk.studio.player().playing() == playing);
            CHECK((desk.studio.player().tick() > held + 5) == playing);
        }
}

TEST_CASE("a folded group of layers that are on opens before a press switches it off (#1171)") {
    Desk desk({390, 844});
    const auto &shown = desk.studio.player();
    desk.tap(desk.button(debug).center());
    desk.tap(desk.row("dotio.menu.layers").center());
    desk.tap(desk.row("dotio.layer.forces").center());
    desk.tap(desk.row("dotio.layer.aids").center());
    REQUIRE(desk.rects("dotio.layer.separation").empty());
    desk.tap(desk.row("dotio.layer.forces").center());
    CHECK_FALSE(desk.rects("dotio.layer.separation").empty());
    CHECK(shown.shown().layers.shows(dotio::Layer::separation_force));
    desk.tap(desk.row("dotio.layer.forces").center());
    CHECK_FALSE(shown.shown().layers.shows(dotio::Layer::separation_force));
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

TEST_CASE("the replay's panel opens one group of layers at a time and leaves the bar free (#1171)") {
    constexpr std::array<std::pair<const char *, const char *>, 3> groups{
        {{"dotio.layer.forces", "dotio.layer.separation"},
         {"dotio.layer.aids", "dotio.layer.sensing"},
         {"dotio.layer.paths", "dotio.layer.recovery"}}};
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Desk desk(size);
        desk.tap(desk.button(debug).center());
        desk.tap(desk.row("dotio.menu.layers").center());
        desk.tap(desk.row("dotio.layer.paths").center());
        for (const auto &[group, part] : groups) {
            CAPTURE(group);
            CHECK(desk.rects(part).empty());
            desk.tap(desk.row(group).center());
            for (const auto &[other, other_part] : groups)
                CHECK(desk.rects(other_part).empty() == (std::string_view(other) != group));
            const Rect panel = desk.rects(dotio::studio_debug_card).front();
            CHECK(inside(panel, size));
            CHECK_FALSE(overlap(panel, desk.bar()));
        }
        const auto &layers = desk.studio.player().shown().layers;
        CHECK_MESSAGE(layers.shows(dotio::Layer::separation_force), "a closed group keeps its layers on");
        CHECK(layers.shows(dotio::Layer::sensing));
        CHECK(layers.shows(dotio::Layer::recover_paths));
    }
}

TEST_CASE("one press on FOLLOW brings the game's view back after a pinch (#1171)") {
    Desk desk({390, 844});
    desk.pinch({195, 380}, 150, 30);
    REQUIRE(desk.camera.pixels_per_unit < dotio::initial_zoom);
    desk.tap(desk.button(follow).center());
    CHECK(desk.camera.pixels_per_unit == dotio::initial_zoom);
    CHECK(desk.studio.following());
    desk.tap(desk.button(follow).center());
    CHECK_FALSE(desk.studio.following());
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

TEST_CASE("the replay's VIEW rows have the replay's cards where the game's menu has the same label (#1277)") {
    Desk desk({1280, 800});
    for (auto &entry : desk.studio.debug_entries())
        if (entry.label == "VIEW" && !entry.active())
            entry.action();
    const auto rows = desk.studio.debug_entries();
    using RowCard = std::pair<std::string_view, std::string_view>;
    for (const auto &[label, card] :
         {RowCard{"ZOOM", "dotio.replay.zoom"}, {"GHOST CAMERA", "dotio.replay.ghost_camera"}}) {
        CAPTURE(label);
        const auto row = std::ranges::find(rows, label, &kinetra::DebugEntry::label);
        REQUIRE(row != rows.end());
        CHECK(row->card == card);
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

TEST_CASE("the maze moves exactly as far as the drag, at the zoom that was set (#1171)") {
    Desk desk({844, 390});
    desk.tap(desk.button(play).center());
    desk.tap(desk.button(debug).center());
    desk.tap(desk.row("dotio.replay.frame_scene").center());
    desk.tap(desk.button(debug).center());
    const Vec2 before = desk.camera.position;
    const float zoom = desk.camera.pixels_per_unit;
    desk.input.touch_down(1, {300, 200});
    desk.run();
    desk.input.touch_move(1, {240, 170});
    desk.run();
    desk.input.touch_up(1);
    desk.run(3);
    CHECK_FALSE(desk.studio.following());
    CHECK_MESSAGE(desk.camera.pixels_per_unit == zoom, "looking around keeps the zoom");
    CHECK(desk.camera.position.x == doctest::Approx(before.x + 60 / zoom).epsilon(1e-4));
    CHECK(desk.camera.position.y == doctest::Approx(before.y - 30 / zoom).epsilon(1e-4));
}

TEST_CASE("WASD looks around in its own direction and frees the replay's camera (#1171)") {
    constexpr std::array<std::pair<Key, Vec2>, 4> directions{
        {{Key::w, {0, 1}}, {Key::a, {-1, 0}}, {Key::s, {0, -1}}, {Key::d, {1, 0}}}};
    for (const auto &[key, direction] : directions) {
        CAPTURE(direction.x);
        CAPTURE(direction.y);
        Desk desk({1280, 800});
        desk.tap(desk.button(play).center());
        const Vec2 before = desk.camera.position;
        desk.input.press(key);
        desk.run(10);
        desk.input.release(key);
        desk.run();
        CHECK_FALSE(desk.studio.following());
        const Vec2 moved = desk.camera.position - before;
        CHECK(moved.x * direction.x + moved.y * direction.y > 1);
        CHECK(std::abs(moved.x * direction.y) + std::abs(moved.y * direction.x) < 0.01f);
    }
}

TEST_CASE("a tap and a trembling finger on the view leave the replay's camera on you (#1171)") {
    Desk desk({390, 844});
    desk.tap({200, 400});
    CHECK(desk.studio.following());
    desk.input.touch_down(1, {200, 400});
    desk.run();
    desk.input.touch_move(1, {205, 396});
    desk.run(3);
    desk.input.touch_up(1);
    desk.run();
    CHECK(desk.studio.following());
    CHECK(desk.on_player());
}

TEST_CASE("a press that starts on the replay's buttons or panel moves no camera (#1171)") {
    for (const bool touch : {true, false}) {
        CAPTURE(touch);
        Desk desk({1280, 800});
        desk.tap(desk.button(debug).center());
        for (const Vec2 from :
             {desk.button(speed).center(), desk.rects(dotio::studio_debug_card).front().center()}) {
            CAPTURE(from.x);
            CAPTURE(from.y);
            const Vec2 to{500, 350};
            if (touch) {
                desk.drag(from, to);
            } else {
                desk.input.move_to(from).press_button(MouseButton::left);
                desk.run();
                desk.input.move_to((from + to) / 2);
                desk.run();
                desk.input.move_to(to);
                desk.run();
                desk.input.release_button(MouseButton::left);
                desk.run();
            }
            CHECK(desk.studio.following());
            CHECK(desk.on_player());
        }
    }
}

TEST_CASE("a drag that starts on the view and ends on the replay's bar does not seek (#1171)") {
    for (const bool touch : {true, false}) {
        CAPTURE(touch);
        Desk desk({390, 844});
        desk.tap(desk.button(play).center());
        const auto before = desk.studio.player().tick();
        const Vec2 from{200, 400}, to{desk.bar().right() - 10, desk.bar().center().y};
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
        desk.run(5);
        CHECK(desk.studio.player().tick() == before);
        CHECK_FALSE(desk.studio.following());
    }
}

TEST_CASE("a finger dragged past either end of the replay's bar lands on its first and last tick (#1171)" *
          doctest::test_suite("long")) {
    Desk desk({390, 844});
    desk.tap(desk.button(play).center());
    const Rect bar = desk.bar();
    const auto &replay = desk.studio.player().replay();
    desk.drag(bar.center(), {bar.right() + 12, bar.center().y});
    for (int frame = 0; frame < 600 && desk.studio.player().seeking(); ++frame)
        desk.run();
    CHECK(desk.studio.player().tick() == replay.last_tick);
    desk.drag(bar.center(), {0, bar.center().y});
    for (int frame = 0; frame < 600 && desk.studio.player().seeking(); ++frame)
        desk.run();
    CHECK(desk.studio.player().tick() == replay.first_tick);
}

TEST_CASE("the free camera and the chosen layers outlast a jump back in the replay (#1171)") {
    Desk desk({390, 844});
    desk.tap(desk.button(debug).center());
    desk.tap(desk.row("dotio.menu.layers").center());
    desk.tap(desk.row("dotio.layer.velocity").center());
    desk.tap(desk.row("dotio.layer.ai_states").center());
    desk.tap(desk.button(debug).center());
    const auto chosen = desk.studio.player().shown().layers;
    REQUIRE(chosen.selected(dotio::Layer::velocity));
    REQUIRE_FALSE(chosen.selected(dotio::Layer::ai_states));
    desk.run(300);
    desk.pinch({195, 380}, 150, 60);
    desk.drag({250, 400}, {120, 330});
    const Vec2 place = desk.camera_in_maze();
    const float zoom = desk.camera.pixels_per_unit;
    const Vec2 player = desk.player();
    const auto tick = desk.studio.player().tick();
    const Rect bar = desk.bar();
    desk.tap({bar.left() + 2, bar.center().y});
    desk.run(5);
    REQUIRE(desk.studio.player().tick() < tick);
    REQUIRE(desk.player() != player);
    CHECK_FALSE(desk.studio.following());
    CHECK(kinetra::length(desk.camera_in_maze() - place) < 0.5f);
    CHECK(desk.camera.pixels_per_unit == zoom);
    CHECK(desk.studio.player().shown().debug);
    CHECK(desk.studio.player().shown().layers == chosen);
}

TEST_CASE("the replay's free camera keeps its place when the maze shifts under you (#1171)") {
    Desk desk({390, 844});
    desk.drag({250, 400}, {120, 330});
    REQUIRE_FALSE(desk.studio.following());
    const Vec2 place = desk.camera_in_maze();
    auto &world = desk.studio.player().shown().simulation();
    const Vec2 before = world.world_offset();
    world.get_player().body.position.x += 40 * dotio::Grid::cell_size;
    desk.run(5);
    REQUIRE(world.world_offset() != before);
    CHECK(kinetra::length(desk.camera_in_maze() - place) < 0.5f);
    CHECK_FALSE(desk.studio.following());
    desk.tap(desk.button(follow).center());
    CHECK(desk.on_player());
}

TEST_CASE("FRAME SCENE shows every corner of the area in which the run's enemies move, in every view" *
          doctest::test_suite("long")) {
    for (const Vec2 size : screens)
        for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(size.x);
            CAPTURE(name);
            Desk desk(size, 1, view);
            desk.tap(desk.button(debug).center());
            desk.tap(desk.row("dotio.replay.frame_scene").center());
            desk.run();
            const Vec2 recorded = desk.studio.player().recorded_view();
            const Vec2 half{std::min(recorded.x, std::max(size.x, dotio::studio_widest_view)),
                            std::min(recorded.y, std::max(size.y, dotio::studio_widest_view))};
            float nearest_edge = size.x;
            for (const Vec2 side : {Vec2{-1, -1}, Vec2{1, -1}, Vec2{-1, 1}, Vec2{1, 1}}) {
                const Vec2 reach =
                    dotio::to_world(Vec2{side.x * half.x, side.y * half.y}) * dotio::Application::active_view;
                const Vec2 at =
                    kinetra_lab::testing::pixel_at(desk.camera, view, desk.camera.position + reach);
                const float inside = std::min({at.x, at.y, size.x - at.x, size.y - at.y});
                CHECK(inside > -0.5f);
                nearest_edge = std::min(nearest_edge, inside);
            }
            CHECK_MESSAGE(nearest_edge < 1, "the scene fills the window");
        }
}

TEST_CASE("a framed replay zooms in small steps while the view tips over, between every two views" *
          doctest::test_suite("long")) {
    constexpr float most_per_frame = 1.04f;
    for (const Vec2 size : screens)
        for (const auto &[from_name, from] : kinetra_lab::testing::scene_views)
            for (const auto &[to_name, to] : kinetra_lab::testing::scene_views) {
                if (from == to)
                    continue;
                CAPTURE(size.x);
                CAPTURE(from_name);
                CAPTURE(to_name);
                Desk desk(size, 1, from);
                desk.tap(desk.button(debug).center());
                desk.tap(desk.row("dotio.replay.frame_scene").center());
                desk.run();
                const float framed = desk.camera.pixels_per_unit;
                float before = framed, largest_step = 1;
                const auto pass_frame = [&] {
                    desk.run();
                    const float now = desk.camera.pixels_per_unit;
                    largest_step = std::max({largest_step, now / before, before / now});
                    before = now;
                };
                kinetra::ViewSwitch tipping{from.mode};
                tipping.follow(to.mode);
                desk.settled = to;
                while (!tipping.settled()) {
                    tipping.advance(frame_seconds, kinetra::ui::Motion{});
                    desk.view = tipping.view();
                    pass_frame();
                }
                for (int frame = 0; frame < 10; ++frame)
                    pass_frame();
                CHECK(largest_step < most_per_frame);
                const float kept = desk.camera.pixels_per_unit;
                desk.tap(desk.row("dotio.replay.frame_scene").center());
                desk.run();
                const float fitted = desk.camera.pixels_per_unit;
                CHECK(kept == doctest::Approx(std::max(framed, fitted)));
            }
}

TEST_CASE("the zoom of FRAME SCENE is the same at every moment of the replay (#1171)" *
          doctest::test_suite("long")) {
    for (const Vec2 size : screens) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        Desk desk(size);
        desk.tap(desk.button(play).center());
        desk.tap(desk.button(debug).center());
        desk.tap(desk.row("dotio.replay.frame_scene").center());
        desk.run();
        const float zoom = desk.camera.pixels_per_unit;
        const Rect bar = desk.bar();
        const auto &player = desk.studio.player();
        for (const float share : {0.f, 1.f, 0.05f, 0.f}) {
            CAPTURE(share);
            desk.drag(bar.center(), {bar.left() + bar.size.x * share, bar.center().y});
            desk.run(5);
            CHECK(desk.camera.pixels_per_unit == zoom);
        }
        REQUIRE(player.tick() == player.replay().first_tick);
        desk.tap(desk.button(follow).center());
        REQUIRE(desk.camera.pixels_per_unit == dotio::initial_zoom);
        desk.tap(desk.row("dotio.replay.frame_scene").center());
        desk.run();
        CHECK_MESSAGE(desk.camera.pixels_per_unit == zoom, "also when pressed at the first tick");
    }
}

TEST_CASE("a replay that claims a huge screen does not zoom out without end (#1171)") {
    const std::string first = "view 44a00000 44480000";
    auto text = kept_text();
    REQUIRE(text.find(first) != std::string::npos);
    text.replace(text.find(first), first.size(), "view 47800000 47800000");
    auto opening = dotio::open_replay(text);
    REQUIRE(opening.replay);
    REQUIRE(opening.replay->view == Vec2{dotio::replay_widest_view, dotio::replay_widest_view});
    dotio::ReplayStudio studio(std::move(*opening.replay));
    studio.player().set_playing(false);
    kinetra::Camera2D camera;
    camera.viewport = {390, 844};
    SyntheticInput input;
    for (const auto &entry : studio.debug_entries())
        if (entry.label == "FRAME SCENE")
            entry.action();
    studio.advance(frame_seconds, input.next_frame(), camera, {});
    const float reach = 2 * dotio::Application::active_view * dotio::world_length(dotio::studio_widest_view);
    CHECK(camera.pixels_per_unit == doctest::Approx(390 / reach));
}

TEST_CASE("an arrow key does not take the replay away from a held place on its bar (#1171)") {
    Desk desk({1280, 800});
    const Rect bar = desk.bar();
    desk.input.move_to(bar.center()).press_button(MouseButton::left);
    desk.run(3);
    const auto held = desk.studio.player().tick();
    desk.input.press(Key::left);
    desk.run();
    desk.input.release(Key::left);
    desk.run(3);
    CHECK(desk.studio.player().tick() == held);
}

TEST_CASE("AIDS switched on in a paused replay shows every enemy at once, and off again none (#1171)") {
    Desk desk({390, 844});
    desk.tap(desk.button(play).center());
    REQUIRE_FALSE(desk.studio.player().playing());
    desk.tap(desk.button(debug).center());
    desk.tap(desk.row("dotio.menu.layers").center());
    const auto count = [&desk](bool aided) {
        std::size_t found = 0;
        for (const auto &enemy : desk.studio.player().shown().simulation().get_enemies())
            found += enemy.is_active && (enemy.aided || !aided);
        return found;
    };
    REQUIRE(count(false) > 0);
    CHECK(count(true) == 0);
    const auto tick = desk.studio.player().tick();
    desk.tap(desk.row("dotio.layer.aids").center());
    CHECK(count(true) == count(false));
    desk.tap(desk.row("dotio.layer.aids").center());
    CHECK(count(true) == 0);
    CHECK(desk.studio.player().tick() == tick);
}

TEST_CASE("the ZOOM row tells the zoom a pinch left (#1171)") {
    Desk desk({390, 844});
    desk.pinch({195, 380}, 150, 60);
    const auto rows = desk.studio.debug_entries();
    const auto zoom = std::ranges::find(rows, "ZOOM", &kinetra::DebugEntry::label);
    REQUIRE(zoom != rows.end());
    CHECK(zoom->value() == kinetra::debug_number_text(desk.camera.pixels_per_unit));
    CHECK(zoom->value() != kinetra::debug_number_text(dotio::initial_zoom));
}

TEST_CASE("FRAME SCENE brings a camera that was left behind back to you and fits closely (#1171)") {
    for (const Vec2 size :
         {Vec2{1280, 800}, Vec2{1024, 600}, Vec2{1920, 1080}, Vec2{844, 390}, Vec2{390, 844}}) {
        CAPTURE(size.x);
        Desk desk(size);
        desk.tap(desk.button(play).center());
        desk.drag({300, 300}, {500, 380});
        REQUIRE_FALSE(desk.studio.following());
        desk.tap(desk.button(debug).center());
        desk.tap(desk.row("dotio.replay.frame_scene").center());
        desk.run();
        CHECK(desk.studio.following());
        CHECK(desk.on_player());
        const Vec2 half = desk.studio.player().recorded_view() * dotio::Application::active_view;
        const float to_simulation = 1 / dotio::world_length(1);
        const Vec2 shown = size * (to_simulation / (2 * desk.camera.pixels_per_unit));
        REQUIRE(half.x > 0);
        CHECK(shown.x >= half.x * 0.999f);
        CHECK(shown.y >= half.y * 0.999f);
        CHECK_MESSAGE(std::min(shown.x / half.x, shown.y / half.y) < 1.01f, "no wider than needed");
    }
}

TEST_CASE("looking around a replay with every layer on plays the very same run (#1171)" *
          doctest::test_suite("long")) {
    dotio::ReplayPlayer plain(kept_replay());
    plain.set_playing(true);
    plain.set_speed(8);
    for (int frame = 0; frame < 5000 && !plain.finished(); ++frame)
        plain.advance(frame_seconds);
    REQUIRE(plain.finished());

    Desk desk({844, 390});
    auto &player = desk.studio.player();
    player.set_speed(8);
    player.shown().debug = true;
    player.shown().layers = dotio::Layers::all();
    desk.pinch({300, 180}, 150, 30);
    desk.drag({400, 200}, {100, 100});
    for (int frame = 0; frame < 5000 && !player.finished(); ++frame)
        desk.run();
    REQUIRE(player.finished());
    CHECK_FALSE(player.divergence());
    CHECK(player.tick() == plain.tick());
    auto &expected = plain.shown().simulation();
    auto &actual = player.shown().simulation();
    CHECK(actual.get_player().body.position == expected.get_player().body.position);
    REQUIRE(actual.get_enemies().get_size() == expected.get_enemies().get_size());
    std::size_t aided = 0, active = 0;
    for (std::size_t slot = 0; slot < expected.get_enemies().get_size(); ++slot) {
        const auto &was = expected.get_enemies()[slot];
        const auto &is = actual.get_enemies()[slot];
        CHECK(is.is_active == was.is_active);
        CHECK(is.body.position == was.body.position);
        active += is.is_active;
        aided += is.is_active && is.aided;
    }
    CHECK(active > 0);
    CHECK_MESSAGE(aided == active, "AIDS shows every enemy");
}

TEST_CASE("on any phone or desktop the open panel leaves the replay's bar and buttons to press (#1171)" *
          doctest::test_suite("long")) {
    constexpr std::array<Vec2, 15> sizes{{{320, 568},
                                          {568, 320},
                                          {375, 667},
                                          {375, 553},
                                          {412, 450},
                                          {667, 375},
                                          {640, 360},
                                          {740, 360},
                                          {412, 915},
                                          {915, 412},
                                          {600, 600},
                                          {768, 1024},
                                          {1024, 768},
                                          {1366, 768},
                                          {1920, 1080}}};
    for (const Vec2 size : sizes) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        for (const bool noted : {false, true}) {
            CAPTURE(noted);
            Desk desk(size);
            if (noted)
                desk.studio.set_note({std::string(dotio::not_kept_note)});
            desk.tap(desk.button(debug).center());
            desk.tap(desk.row("dotio.menu.layers").center());
            for (const auto *part : {"dotio.layer.forces", "dotio.layer.aids"})
                desk.tap(desk.row(part).center());
            const Rect panel = desk.rects(dotio::studio_debug_card).front();
            CHECK(inside(panel, size));
            CHECK_FALSE(overlap(panel, desk.bar()));
            const float widest =
                kinetra::ui::text_width(desk.theme, kinetra::ui::TextRole::body, "DOWNLOAD") *
                kinetra::DebugMenu::scale(size);
            for (std::size_t each = 0; each < button_count; ++each) {
                CAPTURE(each);
                const Rect button = desk.button(static_cast<Button>(each));
                CHECK(inside(button, size));
                CHECK(button.size.x >= widest);
                CHECK_FALSE(overlap(panel, button));
            }
            desk.tap(desk.button(debug).center());
            CHECK_FALSE(desk.studio.debug_open());
        }
    }
}

TEST_CASE("on a dense display the replay's panel stays on the screen, off the bar and buttons (#1171)") {
    for (const float density : {1.5f, 2.f}) {
        CAPTURE(density);
        const Vec2 size{3840, 2160};
        Desk desk(size, density);
        desk.tap(desk.button(debug).center());
        desk.tap(desk.row("dotio.menu.layers").center());
        const Rect panel = desk.rects(dotio::studio_debug_card).front();
        CHECK(inside(panel, size));
        CHECK_FALSE(overlap(panel, desk.bar()));
        for (std::size_t each = 0; each < button_count; ++each)
            CHECK_FALSE(overlap(panel, desk.button(static_cast<Button>(each))));
    }
}

namespace {
struct ListButtons {
    Rect panel, rows;
    std::vector<Rect> buttons;
};

ListButtons list_buttons(Vec2 size, bool can_open) {
    dotio::ReplayList list({}, can_open);
    const auto theme = dotio::theme();
    const auto input = SyntheticInput{}.next_frame();
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(size), state);
    list.frame(frame, {{0, 0}, size}, true);
    std::vector<Rect> rects;
    for (const auto &entry : frame.explained().entries())
        rects.push_back(entry.rect);
    REQUIRE(rects.size() == (can_open ? 6 : 5));
    return {rects[0], rects[1], {rects.begin() + 2, rects.end()}};
}
}

TEST_CASE("on a phone 360 to 430 wide every label of the REPLAYS panel fits inside its button (#1290)") {
    constexpr std::array<std::string_view, 4> labels{"BACK", "PLAY", "DOWNLOAD", "OPEN A FILE"};
    const auto theme = dotio::theme();
    for (const Vec2 size : {Vec2{390, 844}, Vec2{360, 640}, Vec2{360, 800}, Vec2{412, 915}, Vec2{430, 932}}) {
        for (const bool can_open : {true, false}) {
            CAPTURE(size.x);
            CAPTURE(can_open);
            const float scale = kinetra::DebugMenu::scale(size);
            const auto shown = list_buttons(size, can_open);
            for (std::size_t each = 0; each < shown.buttons.size(); ++each) {
                CAPTURE(labels[each]);
                const Rect button = shown.buttons[each];
                const float label =
                    kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, labels[each]) * scale;
                CHECK(label + 2 * theme.metrics.border_width * scale < button.size.x);
                CHECK(button.left() >= shown.panel.left());
                CHECK(button.right() <= shown.panel.right());
                CHECK(button.bottom() <= shown.panel.bottom());
                CHECK_FALSE(overlap(button, shown.rows));
                for (std::size_t other = 0; other < each; ++other)
                    CHECK_FALSE(overlap(button, shown.buttons[other]));
            }
        }
    }
}

TEST_CASE("on a desktop window the buttons of the REPLAYS panel keep one row (#1290)") {
    for (const Vec2 size : {Vec2{640, 480}, Vec2{980, 730}, Vec2{1280, 800}, Vec2{1920, 1080}}) {
        for (const bool can_open : {true, false}) {
            CAPTURE(size.x);
            CAPTURE(can_open);
            const auto shown = list_buttons(size, can_open);
            for (const Rect button : shown.buttons) {
                CHECK(button.top() == shown.buttons.front().top());
                CHECK(button.size == shown.buttons.front().size);
            }
        }
    }
}

namespace {
bool label_fits(std::string_view label, Rect button, const kinetra::ui::Theme &theme, float scale) {
    const float width = kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, label) * scale;
    return width + 2 * theme.metrics.border_width * scale <= button.size.x;
}

std::vector<dotio::ListedReplay> two_replays() {
    std::vector<dotio::ListedReplay> replays(2);
    replays[0].entry = "first";
    replays[1].entry = "second";
    return replays;
}
}

TEST_CASE("at every width from a small phone to a desktop, upright or on its side, the REPLAYS labels fit "
          "and take a second row only where one is too narrow (#1290)") {
    constexpr std::array<std::string_view, 4> labels{"BACK", "PLAY", "DOWNLOAD", "OPEN A FILE"};
    const auto theme = dotio::theme();
    float widest = 0;
    for (const auto label : labels)
        widest = std::max(widest, kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, label));
    int one_row = 0, two_rows = 0;
    for (int width = 320; width <= 1100; ++width) {
        for (const float height : {360.f, 430.f, 640.f, 932.f}) {
            const Vec2 size{static_cast<float>(width), height};
            CAPTURE(size.x);
            CAPTURE(size.y);
            const float scale = kinetra::DebugMenu::scale(size);
            const auto shown = list_buttons(size, true);
            const auto &buttons = shown.buttons;
            for (std::size_t each = 0; each < buttons.size(); ++each) {
                CAPTURE(labels[each]);
                CHECK(label_fits(labels[each], buttons[each], theme, scale));
                CHECK(buttons[each].bottom() <= shown.panel.bottom());
                CHECK_FALSE(overlap(buttons[each], shown.rows));
            }
            const bool split = buttons.back().top() > buttons.front().top();
            const float quarter = (shown.rows.size.x - 3 * theme.metrics.gap * scale) / 4;
            const float needed = (widest + 2 * theme.metrics.padding) * scale;
            if (std::abs(quarter - needed) > 0.01f)
                CHECK(split == (quarter < needed));
            ++(split ? two_rows : one_row);
        }
    }
    CHECK(one_row > 0);
    CHECK(two_rows > 0);
}

TEST_CASE("on a phone each REPLAYS button does what its label says, in both rows, and the space between them "
          "does nothing (#1290)") {
    using dotio::ListAction;
    for (const Vec2 size : {Vec2{390, 844}, Vec2{360, 640}}) {
        CAPTURE(size.x);
        const auto theme = dotio::theme();
        dotio::ReplayList list(two_replays(), true);
        kinetra::ui::FrameState state;
        SyntheticInput input;
        int finger = 0;
        const auto step = [&] {
            const auto now = input.next_frame();
            kinetra::ui::Frame frame(now, theme, kinetra::DebugMenu::scale(size), state);
            return list.frame(frame, {{0, 0}, size}, false).action;
        };
        const auto tap = [&](Vec2 at) {
            input.touch_tap(++finger, at);
            const auto action = step();
            CHECK(step() == ListAction::none);
            return action;
        };
        step();
        const auto buttons = list_buttons(size, true).buttons;
        const Rect back_button = buttons[0], play_button = buttons[1], download_button = buttons[2],
                   open_button = buttons[3];
        REQUIRE(download_button.top() > back_button.bottom());
        CHECK(play_button.top() == back_button.top());
        CHECK(open_button.top() == download_button.top());
        CHECK(play_button.left() > back_button.right());
        CHECK(open_button.left() > download_button.right());

        constexpr std::array expected{ListAction::back, ListAction::play, ListAction::download,
                                      ListAction::open};
        for (std::size_t each = 0; each < buttons.size(); ++each) {
            CAPTURE(each);
            const Rect button = buttons[each];
            CHECK(tap(button.center()) == expected[each]);
            CHECK(tap({button.left() + 2, button.top() + 2}) == expected[each]);
            CHECK(tap({button.right() - 2, button.bottom() - 2}) == expected[each]);
        }
        const float between = (back_button.bottom() + download_button.top()) / 2;
        CHECK(tap({back_button.center().x, between}) == ListAction::none);
        CHECK(tap({play_button.center().x, between}) == ListAction::none);
    }
}

TEST_CASE("on a phone the REPLAYS list gives up the height of the second button row and no more (#1290)") {
    const auto theme = dotio::theme();
    for (const Vec2 size : {Vec2{320, 568}, Vec2{360, 640}, Vec2{390, 844}, Vec2{430, 932}}) {
        CAPTURE(size.x);
        const auto shown = [&](bool can_open) {
            dotio::ReplayList list(two_replays(), can_open);
            list.set_note({"Saved.", false});
            const auto input = SyntheticInput{}.next_frame();
            kinetra::ui::FrameState state;
            kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(size), state);
            list.frame(frame, {{0, 0}, size}, true);
            std::vector<Rect> rects;
            for (const auto &entry : frame.explained().entries())
                rects.push_back(entry.rect);
            REQUIRE(rects.size() == (can_open ? 6 : 5));
            return rects;
        };
        const auto three = shown(false), four = shown(true);
        const float gap = theme.metrics.gap * kinetra::DebugMenu::scale(size);
        REQUIRE(four.back().top() > four[2].top());
        CHECK(four[2].size.y == doctest::Approx(three[2].size.y));
        CHECK(four[1].top() == doctest::Approx(three[1].top()));
        CHECK(four[1].size.y == doctest::Approx(three[1].size.y - three[2].size.y - gap));
    }
}

TEST_CASE("a page that cannot open files keeps its three REPLAYS buttons in one row on a phone (#1290)") {
    constexpr std::array<std::string_view, 3> labels{"BACK", "PLAY", "DOWNLOAD"};
    const auto theme = dotio::theme();
    for (int width = 320; width <= 430; ++width) {
        const Vec2 size{static_cast<float>(width), 800};
        CAPTURE(width);
        const auto shown = list_buttons(size, false);
        REQUIRE(shown.buttons.size() == labels.size());
        for (std::size_t each = 0; each < labels.size(); ++each) {
            CHECK(shown.buttons[each].top() == shown.buttons.front().top());
            CHECK(label_fits(labels[each], shown.buttons[each], theme, kinetra::DebugMenu::scale(size)));
        }
    }
}

TEST_CASE("an enemy that appears in a replay counts from its arrival, also after a jump back or ahead") {
    dotio::ReplayPlayer player(kept_replay());
    const auto arrivals = [&] {
        std::vector<std::optional<double>> passed;
        for (std::size_t slot = 0; slot < player.shown().simulation().get_enemies().get_size(); ++slot)
            passed.push_back(player.shown().seconds_since_arrival(slot));
        return passed;
    };
    const auto just_arrived = [&] {
        return std::ranges::any_of(arrivals(), [](const auto &passed) { return passed && *passed < 0.05; });
    };
    int compared = 0;
    for (int frame = 0; frame < 3000 && !player.finished() && compared < 3; ++frame) {
        player.step();
        if (!just_arrived())
            continue;
        const auto at = player.tick();
        const auto then = arrivals();
        CAPTURE(at);
        for (int more = 0; more < 120 && !player.finished(); ++more)
            player.step();
        player.seek(at);
        for (int wait = 0; wait < 600 && player.seeking(); ++wait)
            player.advance(frame_seconds);
        REQUIRE(player.tick() == at);
        const auto again = arrivals();
        REQUIRE(again.size() == then.size());
        for (std::size_t slot = 0; slot < then.size(); ++slot)
            if (then[slot] && *then[slot] < 0.5)
                CHECK(
                    (again[slot] == then[slot] || (!again[slot] && at % dotio::replay_snapshot_ticks < 60)));
        ++compared;
    }
    CHECK(compared == 3);
}
