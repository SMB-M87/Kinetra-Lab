// Window-free tests of Dotio's minimap (#489): where its panels sit, what each style shows, and
// what a press, M and a click do through the session.
#include "dotio/application.h"
#include "dotio/presentation/hud_file.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/theme.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/placement.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

namespace {
using dotio::MapEnemies;
using dotio::MapFog;
using dotio::MapPlacement;
using dotio::MapStyle;
using kinetra::Key;
using kinetra::SyntheticInput;
using kinetra::Vec2;

/// Where the pointer rests between clicks: over the world, away from the panels.
constexpr Vec2 rest{600, 500};

kinetra::Camera2D window(Vec2 viewport = {1280, 800}) {
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}

void run(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames = 3) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(1.0 / 60, input.next_frame(), camera);
}

/// The rectangle of the first screen element with `card` in the last frame of `session`.
std::optional<kinetra::ui::Rect> rect_of(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}

bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.corner.x < b.corner.x + b.size.x && b.corner.x < a.corner.x + a.size.x &&
           a.corner.y < b.corner.y + b.size.y && b.corner.y < a.corner.y + a.size.y;
}

bool inside(const kinetra::ui::Rect &rect, Vec2 viewport) {
    return rect.corner.x >= 0 && rect.corner.y >= 0 && rect.corner.x + rect.size.x <= viewport.x &&
           rect.corner.y + rect.size.y <= viewport.y;
}

/// One frame of `application` alone with `camera`.
void frame(dotio::Application &application, kinetra::Camera2D &camera) {
    application.advance(dotio::Application::tick_seconds, {}, camera);
}

bool same(kinetra::Color a, kinetra::Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

} // namespace

TEST_CASE("the small map sits top right below the toolbar, clear of the HUD and the touch sticks") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{360, 640}}) {
        INFO(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        application.statistics = true;
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        // Touch shows the sticks and moves the bars between them.
        input.touch_tap(1, {viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        const auto map = rect_of(*session, "dotio.hud.map");
        REQUIRE(map.has_value());
        CHECK(inside(*map, viewport));
        CHECK(map->corner.y >= kinetra::SettingsOverlay::toolbar_height);
        CHECK(map->corner.x + map->size.x > viewport.x * 0.9f);
        for (const std::string_view other :
             {"dotio.hud.health", "dotio.hud.mana", "dotio.hud.bullet_speed", "dotio.hud.rates",
              "dotio.hud.population", "dotio.hud.move_stick", "dotio.hud.fire_stick",
              "dotio.settings.settings_button", "dotio.settings.debug_button", "dotio.hud.help"}) {
            INFO(other);
            if (const auto shown = rect_of(*session, other))
                CHECK_FALSE(overlap(*map, *shown));
        }
    }
}

TEST_CASE("the small map goes below the frame-time graph and gives way to the inspector") {
    dotio::Application application(42);
    const auto theme = dotio::theme();
    const Vec2 viewport{1280, 800};
    const auto plain = dotio::map_layout(application, theme, viewport, false);
    REQUIRE(plain.corner.has_value());
    CHECK_FALSE(plain.large.has_value());
    application.frame_times = true;
    const auto graphed = dotio::map_layout(application, theme, viewport, false);
    REQUIRE(graphed.corner.has_value());
    CHECK(graphed.corner->corner.y > plain.corner->corner.y);
    CHECK_FALSE(dotio::map_layout(application, theme, viewport, true).corner.has_value());

    // The large map, open, takes the middle of the window and hides the small one.
    application.large_map = true;
    const auto open = dotio::map_layout(application, theme, viewport, false);
    CHECK_FALSE(open.corner.has_value());
    REQUIRE(open.large.has_value());
    CHECK(inside(*open.large, viewport));
    CHECK(open.large->center().x == doctest::Approx(viewport.x / 2));
    CHECK(open.large->center().y == doctest::Approx(viewport.y / 2));
    CHECK(inside(open.large_map, viewport));

    // Each placement keeps to its own panels.
    const MapStyle corner_only{MapPlacement::corner, MapEnemies::none, MapFog::dark};
    const MapStyle large_only{MapPlacement::large, MapEnemies::none, MapFog::dark};
    CHECK(dotio::map_layout(application, theme, viewport, false, {}, corner_only).corner.has_value());
    CHECK_FALSE(dotio::map_layout(application, theme, viewport, false, {}, corner_only).large.has_value());
    CHECK(dotio::map_layout(application, theme, viewport, false, {}, large_only).large.has_value());
    application.large_map = false;
    CHECK_FALSE(dotio::map_layout(application, theme, viewport, false, {}, large_only).corner.has_value());
}

/// The ticks `session` runs in `frames` frames of 1/60 s.
std::uint64_t ticks_in(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                       int frames = 3) {
    std::uint64_t ticks = 0;
    for (int frame = 0; frame < frames; ++frame) {
        session.advance(1.0 / 60, input.next_frame(), camera);
        ticks += session.application().ticks_run();
    }
    return ticks;
}

TEST_CASE("a click on the small map opens the large map, the world runs on, and M or a click closes it") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    auto &player = application.simulation().get_player();
    const auto map = rect_of(*session, "dotio.hud.map");
    REQUIRE(map.has_value());

    player.cooldown = 0;
    player.mana = player.max_mana;
    input.move_to(map->center()).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    CHECK(ticks_in(*session, input, camera) > 0);
    CHECK(application.large_map);
    CHECK_FALSE(application.paused());
    CHECK_MESSAGE(player.cooldown == 0, "the click on the map must not shoot");
    CHECK(rect_of(*session, "dotio.hud.large_map").has_value());
    CHECK_FALSE(rect_of(*session, "dotio.hud.map").has_value());

    input.tap(Key::m);
    run(*session, input, camera);
    CHECK_FALSE(application.large_map);
    CHECK_FALSE(application.paused());

    input.tap(Key::m);
    run(*session, input, camera);
    REQUIRE(application.large_map);
    input.move_to(rest).click();
    run(*session, input, camera, 1);
    CHECK_FALSE(application.large_map);
    CHECK_MESSAGE(player.cooldown == 0, "the click that closes the map must not shoot");

    // A world paused in debug mode stays paused with the map open and after it.
    application.time().set_paused(true);
    input.tap(Key::m);
    run(*session, input, camera);
    CHECK(application.large_map);
    CHECK(application.paused());
    input.tap(Key::m);
    run(*session, input, camera);
    CHECK(application.paused());
}

TEST_CASE("with debug mode off, Space, T, V and the large map leave Dotio's clock running (#942)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE_FALSE(application.debug);
    REQUIRE(dotio::map_style.placement != dotio::MapPlacement::corner);

    const double started = application.simulation().survival_seconds();
    for (const Key key : {Key::space, Key::t, Key::v, Key::m}) {
        CAPTURE(static_cast<int>(key));
        input.tap(key);
        CHECK(ticks_in(*session, input, camera, 6) > 0);
        CHECK_FALSE(application.paused());
        CHECK(application.time().speed() == 1.0);
    }
    CHECK(application.large_map);
    // Press each key again with the large map open: the clock still runs.
    for (const Key key : {Key::space, Key::t, Key::v}) {
        CAPTURE(static_cast<int>(key));
        input.tap(key);
        CHECK(ticks_in(*session, input, camera, 6) > 0);
        CHECK_FALSE(application.paused());
    }
    CHECK(application.simulation().survival_seconds() > started);
}

TEST_CASE("the map shows the explored cells in the style's fog, the style's enemies and the player last") {
    dotio::Application application(42);
    auto camera = window({1920, 1080});
    frame(application, camera);
    auto &world = application.simulation();
    const auto theme = dotio::theme();
    const auto player = world.get_player().body.position;
    // One enemy beside the player, on screen, and one far out of view.
    world.add_enemy(player + Vec2{300, 0}, player, 5);
    world.add_enemy(player + Vec2{5000, 0}, player, 5);
    std::size_t active = 0;
    for (const auto &enemy : world.get_enemies())
        active += enemy.is_active ? std::size_t{1} : std::size_t{0};
    REQUIRE(active >= 2);

    const MapStyle dark{MapPlacement::corner_and_large, MapEnemies::none, MapFog::dark};
    const auto small = dotio::map_content(application, theme, camera, false, dark);
    // corner_columns x corner_rows cells around the camera, at 4 world units a cell.
    CHECK(small.world.max.x - small.world.min.x == doctest::Approx(dotio::corner_columns * 4.f));
    CHECK(small.world.max.y - small.world.min.y == doctest::Approx(dotio::corner_rows * 4.f));
    CHECK(small.world.center().x == doctest::Approx(camera.position.x));
    REQUIRE(small.camera.has_value());
    REQUIRE_FALSE(small.areas.empty());
    std::size_t floors = 0, walls = 0;
    for (const auto &area : small.areas) {
        floors += same(area.color, theme.colors.text) ? std::size_t{1} : std::size_t{0};
        walls += same(area.color, theme.colors.border) ? std::size_t{1} : std::size_t{0};
    }
    CHECK(floors > 0);
    CHECK(walls > 0);
    CHECK(floors + walls == small.areas.size());
    REQUIRE(small.marks.size() == 1);
    CHECK(same(small.marks.back().color, dotio::player_color));

    const MapStyle on_screen{MapPlacement::corner_and_large, MapEnemies::on_screen, MapFog::dark};
    const auto near = dotio::map_content(application, theme, camera, false, on_screen);
    const auto has_mark = [](const dotio::MapContent &content, Vec2 at) {
        return std::ranges::any_of(content.marks, [at](const auto &mark) {
            return mark.at.x == doctest::Approx(at.x) && mark.at.y == doctest::Approx(at.y);
        });
    };
    CHECK(has_mark(near, dotio::to_world(player + Vec2{300, 0})));
    CHECK_FALSE(has_mark(near, dotio::to_world(player + Vec2{5000, 0})));
    CHECK(same(near.marks.back().color, dotio::player_color));
    const MapStyle simulated{MapPlacement::corner_and_large, MapEnemies::simulated, MapFog::dark};
    const auto all = dotio::map_content(application, theme, camera, true, simulated);
    CHECK(all.marks.size() == active + 1);
    CHECK(has_mark(all, dotio::to_world(player + Vec2{5000, 0})));

    // The maze's colors: black floor, walls in wall_color.
    const MapStyle maze{MapPlacement::corner_and_large, MapEnemies::none, MapFog::maze_colors};
    std::size_t black = 0;
    for (const auto &area : dotio::map_content(application, theme, camera, false, maze).areas)
        black += same(area.color, kinetra::Color{0, 0, 0}) ? std::size_t{1} : std::size_t{0};
    CHECK(black == floors);

    // Fading: cells seen before, out of the player's view now, dim.
    const MapStyle fading{MapPlacement::corner_and_large, MapEnemies::none, MapFog::fading};
    const auto now = dotio::map_content(application, theme, camera, true, fading);
    CHECK(std::ranges::none_of(now.areas,
                               [&](const auto &area) { return same(area.color, theme.colors.dim); }));
    world.get_player().body.position = player + Vec2{3000, 0};
    frame(application, camera);
    const auto later = dotio::map_content(application, theme, camera, true, fading);
    CHECK(std::ranges::any_of(later.areas,
                              [&](const auto &area) { return same(area.color, theme.colors.dim); }));
    CHECK(std::ranges::any_of(later.areas,
                              [&](const auto &area) { return same(area.color, theme.colors.text); }));
    // The large map holds every explored cell and the camera's view.
    REQUIRE(later.camera.has_value());
    CHECK(later.world.min.x <= later.camera->min.x);
    CHECK(later.world.max.x >= later.camera->max.x);
    CHECK(later.world.max.x - later.world.min.x > 3000.f / 25);
}

namespace {
/// Clicks the first screen element with `card` in the last frame of `session`, then rests.
void click_card(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                std::string_view card) {
    INFO(card);
    const auto rect = rect_of(session, card);
    REQUIRE(rect.has_value());
    input.move_to(rect->center()).click();
    run(session, input, camera, 1);
    input.move_to(rest);
}
} // namespace

TEST_CASE("in debug mode Space, T and V hold the time with the large map open (#942)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    application.debug = true;
    auto &time = application.time();
    input.tap(Key::m);
    run(*session, input, camera);
    REQUIRE(application.large_map);
    REQUIRE_FALSE(time.paused());

    input.tap(Key::space);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(time.paused(), "Space pauses with the map open");
    CHECK(ticks_in(*session, input, camera, 6) == 0);

    input.tap(Key::t);
    CHECK_MESSAGE(ticks_in(*session, input, camera, 1) == 1, "T runs exactly one tick under the map");
    CHECK(time.paused());
    CHECK(ticks_in(*session, input, camera, 6) == 0);

    input.tap(Key::v);
    run(*session, input, camera, 1);
    CHECK(time.speed() == 0.5);

    input.tap(Key::space);
    run(*session, input, camera, 1);
    CHECK_FALSE(time.paused());
    CHECK(ticks_in(*session, input, camera, 12) > 0);
    CHECK(application.large_map);
}

TEST_CASE("the settings panel pauses Dotio over the large map, and its resume runs it on with the map "
          "still open (#942)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE_FALSE(application.debug);
    input.tap(Key::m);
    run(*session, input, camera);
    REQUIRE(application.large_map);

    click_card(*session, input, camera, "dotio.settings.settings_button");
    REQUIRE(rect_of(*session, "dotio.settings.panel").has_value());
    CHECK(application.paused());
    CHECK(ticks_in(*session, input, camera, 6) == 0);

    click_card(*session, input, camera, "dotio.settings.resume");
    REQUIRE_FALSE(rect_of(*session, "dotio.settings.panel").has_value());
    CHECK(application.large_map);
    CHECK_FALSE(application.paused());
    CHECK(ticks_in(*session, input, camera, 6) > 0);
}

TEST_CASE("a moved small map sits at its placement in every window, inside it below the toolbar (#943)") {
    dotio::Application application(42);
    const auto theme = dotio::theme();
    using kinetra::ui::Anchor;
    using kinetra::ui::Placement;
    for (const Vec2 viewport : {Vec2{1920, 1080}, Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const float scale = kinetra::DebugMenu::scale(viewport);
        // Without places: today's layout, top right below the toolbar.
        const auto automatic = dotio::map_layout(application, theme, viewport, false);
        REQUIRE(automatic.corner.has_value());
        CHECK(automatic.corner->right() == doctest::Approx(viewport.x - kinetra::hud::margin));
        CHECK(automatic.corner->top() ==
              doctest::Approx(kinetra::SettingsOverlay::toolbar_height + kinetra::hud::margin));
        CHECK_FALSE(automatic.minimized);

        dotio::HudPlaces places;
        places.map.placement = Placement{Anchor::bottom_left, {10, -10}};
        const auto moved = dotio::map_layout(application, theme, viewport, false, places);
        REQUIRE(moved.corner.has_value());
        CHECK(moved.corner->size == automatic.corner->size);
        CHECK(moved.corner->left() == doctest::Approx(10 * scale));
        CHECK(moved.corner->bottom() == doctest::Approx(viewport.y - 10 * scale));
        CHECK(inside(*moved.corner, viewport));
        CHECK(moved.corner_map.corner.x - moved.corner->corner.x ==
              doctest::Approx(automatic.corner_map.corner.x - automatic.corner->corner.x));
        const auto back = kinetra::ui::placement_of(*moved.corner, dotio::hud_area(viewport), scale);
        CHECK(back.anchor == Anchor::bottom_left);
        CHECK(back.offset.x == doctest::Approx(10));
        CHECK(back.offset.y == doctest::Approx(-10));

        // A place past the window, or over the toolbar, is kept inside, below the toolbar.
        places.map.placement = Placement{Anchor::top_right, {500, -500}};
        const auto clamped = dotio::map_layout(application, theme, viewport, false, places);
        REQUIRE(clamped.corner.has_value());
        CHECK(inside(*clamped.corner, viewport));
        CHECK(clamped.corner->top() >= kinetra::SettingsOverlay::toolbar_height);

        // The inspector and the large map still hide it.
        CHECK_FALSE(dotio::map_layout(application, theme, viewport, true, places).corner.has_value());
    }
}

TEST_CASE("a minimized small map is its title row with the button in it (#943)") {
    dotio::Application application(42);
    const auto theme = dotio::theme();
    const Vec2 viewport{1280, 800};
    const float row = theme.metrics.row_height * kinetra::DebugMenu::scale(viewport);
    const auto open = dotio::map_layout(application, theme, viewport, false);
    REQUIRE(open.corner.has_value());
    CHECK(open.corner->contains(open.minimize.center()));
    CHECK(open.minimize.top() == doctest::Approx(open.corner->top()));
    CHECK(open.minimize.right() == doctest::Approx(open.corner->right()));
    CHECK(open.minimize.size.y == doctest::Approx(row));

    dotio::HudPlaces places;
    places.map_minimized = true;
    const auto minimized = dotio::map_layout(application, theme, viewport, false, places);
    REQUIRE(minimized.corner.has_value());
    CHECK(minimized.minimized);
    CHECK(minimized.corner->size.y == doctest::Approx(row));
    CHECK(minimized.corner->size.x == doctest::Approx(open.corner->size.x));
    CHECK(minimized.corner->corner == open.corner->corner);
    CHECK(minimized.corner_map.size == Vec2{});
    CHECK(minimized.minimize == open.minimize);
}

TEST_CASE("the map's - button minimizes it and + restores it without the large map or a shot (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &application = session->application();
    auto &player = application.simulation().get_player();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto open = rect_of(*session, "dotio.hud.map");
    const auto button = rect_of(*session, "dotio.hud.map_minimize");
    REQUIRE(open.has_value());
    REQUIRE(button.has_value());

    const auto press = [&](Vec2 at) {
        player.cooldown = 0;
        player.mana = player.max_mana;
        input.move_to(at).click();
        run(*session, input, camera, 1);
        input.move_to(rest);
        run(*session, input, camera);
        CHECK_FALSE(application.large_map);
        CHECK_MESSAGE(player.cooldown == 0, "a press on the map's button must not shoot");
    };
    press(button->center());
    const auto minimized = rect_of(*session, "dotio.hud.map");
    REQUIRE(minimized.has_value());
    CHECK(minimized->size.y < open->size.y / 3);
    CHECK(dotio::saved_hud(*store).map_minimized);

    // + restores it.
    press(button->center());
    CHECK(rect_of(*session, "dotio.hud.map")->size.y == doctest::Approx(open->size.y));
    CHECK_FALSE(dotio::saved_hud(*store).map_minimized);

    // A press elsewhere on the minimized title restores it too.
    press(button->center());
    REQUIRE(rect_of(*session, "dotio.hud.map")->size.y < open->size.y / 3);
    press({open->left() + 4, open->top() + 4});
    CHECK(rect_of(*session, "dotio.hud.map")->size.y == doctest::Approx(open->size.y));

    // A memory whose settings last only the run, as a test's or a capture's, saves nothing.
    const auto own = std::make_shared<kinetra_lab::GuideMemory>();
    session = dotio::create_session(42, dotio::default_difficulty, own);
    input.move_to(rest);
    run(*session, input, camera);
    input.move_to(button->center()).click();
    run(*session, input, camera, 1);
    CHECK(rect_of(*session, "dotio.hud.map")->size.y < open->size.y / 3);
    CHECK(own->store->entries().empty());
}

// Tester's cases (SMB-M87/Kinetra-Lab#982): places used together, as the session and a player
// use them.

TEST_CASE("an element that is faded or minimized but not moved keeps its automatic place, and moving one "
          "leaves the other (#943)") {
    dotio::Application application(42);
    const auto theme = dotio::theme();
    const auto width = [](std::string_view text) { return dotio::hud_text_width(text); };
    for (const Vec2 viewport : {Vec2{1920, 1080}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        const auto map = dotio::map_layout(application, theme, viewport, false);
        const auto bars = dotio::hud_layout(application, viewport, width);
        REQUIRE(map.corner.has_value());

        dotio::HudPlaces faded;
        faded.map.opacity = 0.5f;
        faded.bars.opacity = 0.3f;
        CHECK(dotio::map_layout(application, theme, viewport, false, faded).corner->corner ==
              map.corner->corner);
        CHECK(dotio::hud_layout(application, viewport, width, nullptr, faded).bars == bars.bars);

        dotio::HudPlaces minimized;
        minimized.map_minimized = true;
        CHECK(dotio::map_layout(application, theme, viewport, false, minimized).corner->corner ==
              map.corner->corner);
        CHECK(dotio::hud_layout(application, viewport, width, nullptr, minimized).bars == bars.bars);

        dotio::HudPlaces map_moved;
        map_moved.map.placement = kinetra::ui::Placement{kinetra::ui::Anchor::center, {}};
        CHECK(dotio::hud_layout(application, viewport, width, nullptr, map_moved).bars == bars.bars);
        dotio::HudPlaces bars_moved;
        bars_moved.bars.placement = kinetra::ui::Placement{kinetra::ui::Anchor::center, {}};
        CHECK(dotio::map_layout(application, theme, viewport, false, bars_moved).corner->corner ==
              map.corner->corner);
    }
}

TEST_CASE(
    "the map and the bars at each of the nine anchors stay inside the window, below the toolbar (#943)") {
    dotio::Application application(42);
    const auto theme = dotio::theme();
    const auto width = [](std::string_view text) { return dotio::hud_text_width(text); };
    for (const Vec2 viewport : {Vec2{1920, 1080}, Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}}) {
        for (std::size_t anchor = 0; anchor < kinetra::ui::anchor_count; ++anchor) {
            for (const bool minimized : {false, true}) {
                CAPTURE(viewport.x);
                CAPTURE(viewport.y);
                CAPTURE(anchor);
                CAPTURE(minimized);
                dotio::HudPlaces places;
                places.map.placement = kinetra::ui::Placement{static_cast<kinetra::ui::Anchor>(anchor), {}};
                places.bars.placement = places.map.placement;
                places.map_minimized = minimized;
                const auto map = dotio::map_layout(application, theme, viewport, false, places);
                REQUIRE(map.corner.has_value());
                CHECK(inside(*map.corner, viewport));
                CHECK(map.corner->top() >= kinetra::SettingsOverlay::toolbar_height);
                CHECK(map.corner->contains(map.minimize.center()));
                const auto bars = dotio::hud_layout(application, viewport, width, nullptr, places).bars_group;
                CHECK(inside(bars, viewport));
                CHECK(bars.top() >= kinetra::SettingsOverlay::toolbar_height);
            }
        }
        // At the center, nothing clamps: the element's middle is the window's.
        dotio::HudPlaces centered;
        centered.map.placement = kinetra::ui::Placement{kinetra::ui::Anchor::center, {}};
        centered.bars.placement = centered.map.placement;
        const auto map = dotio::map_layout(application, theme, viewport, false, centered);
        CHECK(map.corner->center().x == doctest::Approx(viewport.x / 2));
        CHECK(map.corner->center().y == doctest::Approx(viewport.y / 2));
        const auto bars = dotio::hud_layout(application, viewport, width, nullptr, centered).bars_group;
        CHECK(bars.center().x == doctest::Approx(viewport.x / 2));
        CHECK(bars.center().y == doctest::Approx(viewport.y / 2));
    }
}

TEST_CASE(
    "a moved, faded map's button follows it, and minimizing keeps its place and opacity in the file (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    dotio::HudPlaces places;
    places.map = {kinetra::ui::Placement{kinetra::ui::Anchor::bottom_left, {20, -20}}, 0.5f};
    places.bars = {kinetra::ui::Placement{kinetra::ui::Anchor::top, {0, 60}}, 0.7f};
    REQUIRE(dotio::save_hud(*store, places));
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &application = session->application();
    auto &player = application.simulation().get_player();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto map = rect_of(*session, "dotio.hud.map");
    const auto button = rect_of(*session, "dotio.hud.map_minimize");
    REQUIRE(map.has_value());
    REQUIRE(button.has_value());
    CHECK(map->left() < camera.viewport.x / 4);
    CHECK(map->bottom() > camera.viewport.y / 2);
    CHECK(map->contains(button->center()));

    player.cooldown = 0;
    player.mana = player.max_mana;
    input.move_to(button->center()).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    CHECK_FALSE(application.large_map);
    CHECK(player.cooldown == 0);
    auto expected = places;
    expected.map_minimized = true;
    CHECK(dotio::saved_hud(*store) == expected);

    // A new session on the same store shows it minimized where it was put.
    session = dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    run(*session, input, camera);
    const auto again = rect_of(*session, "dotio.hud.map");
    REQUIRE(again.has_value());
    CHECK(again->size.y < map->size.y / 3);
    // Folded against its nearest side edge, in the corner the map was in (D5).
    CHECK(again->left() == doctest::Approx(kinetra::hud::margin));
    CHECK(again->bottom() == doctest::Approx(map->bottom()));
}

TEST_CASE(
    "a press where a minimized map's body was reaches the world, and M still opens the large map (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    dotio::HudPlaces places;
    places.map_minimized = true;
    REQUIRE(dotio::save_hud(*store, places));
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &application = session->application();
    auto &player = application.simulation().get_player();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto title = rect_of(*session, "dotio.hud.map");
    REQUIRE(title.has_value());
    const auto open = dotio::map_layout(application, dotio::theme(), camera.viewport, false);
    REQUIRE(open.corner.has_value());
    REQUIRE(title->size.y < open.corner->size.y / 3);

    // Where the map was, below its title row, is world again: the press shoots.
    player.cooldown = 0;
    player.mana = player.max_mana;
    input.move_to({open.corner->center().x, title->bottom() + (open.corner->bottom() - title->bottom()) / 2})
        .click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    CHECK_FALSE(application.large_map);
    CHECK_MESSAGE(player.cooldown > 0, "the press below a minimized map's title is a shot");
    CHECK(dotio::saved_hud(*store).map_minimized);

    input.tap(Key::m);
    run(*session, input, camera);
    CHECK(application.large_map);
    CHECK(rect_of(*session, "dotio.hud.large_map").has_value());
    input.tap(Key::m);
    run(*session, input, camera);
    CHECK_FALSE(application.large_map);
    CHECK(rect_of(*session, "dotio.hud.map")->size.y == doctest::Approx(title->size.y));
}

// Step 4 of #943 (mockup C): the grips and the buttons in play.

namespace {
/// Drags the grip with `card` of `session` by `by` with the mouse, a frame per step, then lets
/// go. Checks on every frame that the press neither shoots nor opens the large map.
void drag_grip(dotio::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
               std::string_view card, Vec2 by) {
    auto &application = session.application();
    auto &player = application.simulation().get_player();
    const auto grip = rect_of(session, card);
    INFO(card);
    REQUIRE(grip.has_value());
    player.cooldown = 0;
    player.mana = player.max_mana;
    input.move_to(grip->center()).press_button(kinetra::MouseButton::left);
    run(session, input, camera, 1);
    for (int step = 1; step <= 4; ++step) {
        input.move_to(grip->center() + by * (float(step) / 4));
        run(session, input, camera, 1);
        CHECK_FALSE(application.large_map);
        CHECK_MESSAGE(player.cooldown == 0, "a press on a grip must not shoot");
    }
    input.release_button(kinetra::MouseButton::left);
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera);
    CHECK_FALSE(application.large_map);
    CHECK(player.cooldown == 0);
}
} // namespace

TEST_CASE(
    "a drag of the map's and the bars' grips moves them, saves them and a new session shows them (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto map = rect_of(*session, "dotio.hud.map");
    const auto bars = rect_of(*session, "dotio.hud.health");
    REQUIRE(map.has_value());
    REQUIRE(bars.has_value());

    // Down and left into the open: no edge or middle to snap to.
    drag_grip(*session, input, camera, "dotio.hud.map_grip", {-300, 200});
    const auto moved_map = rect_of(*session, "dotio.hud.map");
    REQUIRE(moved_map.has_value());
    CHECK(moved_map->left() == doctest::Approx(map->left() - 300).epsilon(0.001));
    CHECK(moved_map->top() == doctest::Approx(map->top() + 200).epsilon(0.001));
    REQUIRE(dotio::saved_hud(*store).map.placement.has_value());

    drag_grip(*session, input, camera, "dotio.hud.bars_grip", {250, -200});
    const auto moved_bars = rect_of(*session, "dotio.hud.health");
    REQUIRE(moved_bars.has_value());
    CHECK(moved_bars->left() == doctest::Approx(bars->left() + 250).epsilon(0.001));
    CHECK(moved_bars->top() == doctest::Approx(bars->top() - 200).epsilon(0.001));
    REQUIRE(dotio::saved_hud(*store).bars.placement.has_value());

    // The issue's Done when: a new session on the same store shows them there.
    auto again =
        dotio::create_session(7, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    run(*again, input, camera);
    CHECK(rect_of(*again, "dotio.hud.map")->corner.x == doctest::Approx(moved_map->corner.x));
    CHECK(rect_of(*again, "dotio.hud.map")->corner.y == doctest::Approx(moved_map->corner.y));
    CHECK(rect_of(*again, "dotio.hud.health")->corner.x == doctest::Approx(moved_bars->corner.x));
    CHECK(rect_of(*again, "dotio.hud.health")->corner.y == doctest::Approx(moved_bars->corner.y));
}

TEST_CASE("a click on a grip keeps the automatic place, and a finger drags a grip as the mouse does (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &player = session->application().simulation().get_player();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    drag_grip(*session, input, camera, "dotio.hud.map_grip", {});
    CHECK_FALSE(dotio::saved_hud(*store).map.placement.has_value());
    // The session wrote its difficulty when it started (dotio/settings.json), never the HUD.
    CHECK_FALSE(store->read(dotio::hud_entry).has_value());

    const auto grip = rect_of(*session, "dotio.hud.bars_grip");
    const auto bars = rect_of(*session, "dotio.hud.health");
    REQUIRE(grip.has_value());
    const auto start = player.body.position;
    input.touch_down(1, grip->center());
    run(*session, input, camera, 1);
    input.touch_move(1, grip->center() + Vec2{300, -150});
    run(*session, input, camera, 2);
    input.touch_up(1);
    run(*session, input, camera, 1);
    CHECK(player.cooldown == 0);
    CHECK(player.body.position.x == doctest::Approx(start.x));
    CHECK(player.body.position.y == doctest::Approx(start.y));
    const auto moved = rect_of(*session, "dotio.hud.health");
    CHECK(moved->left() == doctest::Approx(bars->left() + 300).epsilon(0.001));
    CHECK(dotio::saved_hud(*store).bars.placement.has_value());
}

TEST_CASE("the map's and the bars' opacity buttons step 100, 70, 40, 100 percent and save (#943)") {
    CHECK(dotio::next_hud_opacity(1) == doctest::Approx(0.7f));
    CHECK(dotio::next_hud_opacity(0.7f) == doctest::Approx(0.4f));
    CHECK(dotio::next_hud_opacity(0.4f) == 1);
    // A saved opacity off the steps still lands on one, never below the least.
    CHECK(dotio::next_hud_opacity(0.3f) == 1);
    CHECK(dotio::next_hud_opacity(0.5f) >= dotio::least_hud_opacity);

    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &application = session->application();
    auto &player = application.simulation().get_player();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    for (const auto card : {"dotio.hud.map_opacity", "dotio.hud.bars_opacity"}) {
        INFO(card);
        const bool map = std::string_view(card) == "dotio.hud.map_opacity";
        for (const float expected : {0.7f, 0.4f, 1.f}) {
            const auto button = rect_of(*session, card);
            REQUIRE(button.has_value());
            player.cooldown = 0;
            input.move_to(button->center()).click();
            run(*session, input, camera, 1);
            input.move_to(rest);
            run(*session, input, camera);
            const auto saved = dotio::saved_hud(*store);
            CHECK((map ? saved.map.opacity : saved.bars.opacity) == doctest::Approx(expected));
            CHECK_FALSE(application.large_map);
            CHECK(player.cooldown == 0);
        }
    }
}

TEST_CASE("RESET HUD returns the map and the bars to today's layout and saves it (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    dotio::HudPlaces places;
    places.map.placement = kinetra::ui::Placement{kinetra::ui::Anchor::bottom_left, {10, -10}};
    places.map.opacity = 0.4f;
    places.map_minimized = true;
    places.bars.placement = kinetra::ui::Placement{kinetra::ui::Anchor::top, {0, 40}};
    places.bars.opacity = 0.7f;
    REQUIRE(dotio::save_hud(*store, places));
    auto camera = window();
    const auto today = [&] {
        auto session = dotio::create_session(42, dotio::default_difficulty);
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera);
        return std::pair{*rect_of(*session, "dotio.hud.map"), *rect_of(*session, "dotio.hud.health")};
    }();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE(rect_of(*session, "dotio.hud.map")->corner != today.first.corner);

    // The panel as the session lays it out: MY DATA has no rows in a test, RESET HUD follows.
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::SettingsOverlay mirror(kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility,
                                                               sound, {}, {},
                                                               {kinetra::ActionRow{"RESET HUD", [] {}}}));
    const auto row = kinetra_lab::settings_row("SIM CONTROLS", dotio::settings_action_rows) - 1;
    input.tap(Key::control);
    run(*session, input, camera, 1);
    SyntheticInput mirrored;
    mirror.update(mirrored.tap(Key::control).next_frame(), camera);
    input.move_to(mirror.row_point(camera.viewport, row)).click();
    run(*session, input, camera, 1);
    input.tap(Key::control);
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);

    CHECK(dotio::saved_hud(*store) == dotio::HudPlaces{});
    CHECK(rect_of(*session, "dotio.hud.map")->corner == today.first.corner);
    CHECK(rect_of(*session, "dotio.hud.map")->size == today.first.size);
    CHECK(rect_of(*session, "dotio.hud.health")->corner == today.second.corner);
}

TEST_CASE("a minimized map slides against its nearest side edge with its name on that side (#943)") {
    dotio::Application application(42, dotio::Balance(dotio::Difficulty::medium));
    const auto theme = dotio::theme();
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 1280}}) {
        CAPTURE(viewport.x);
        dotio::HudPlaces places;
        places.map_minimized = true;
        // Today's place is top right: the bar stays there, its name right.
        auto layout = dotio::map_layout(application, theme, viewport, false, places);
        REQUIRE(layout.corner.has_value());
        CHECK(layout.name_right);
        CHECK(layout.corner->right() == doctest::Approx(viewport.x - kinetra::hud::margin));
        // A map on the left folds against the left edge, its name left; one at the bottom keeps
        // the bar at its bottom.
        places.map.placement = kinetra::ui::Placement{kinetra::ui::Anchor::bottom_left, {40, -30}};
        layout = dotio::map_layout(application, theme, viewport, false, places);
        CHECK_FALSE(layout.name_right);
        CHECK(layout.corner->left() == doctest::Approx(kinetra::hud::margin));
        const float scale = kinetra::DebugMenu::scale(viewport);
        CHECK(layout.corner->bottom() == doctest::Approx(viewport.y - 30 * scale));
        // A map just right of the middle folds to the right.
        places.map.placement = kinetra::ui::Placement{kinetra::ui::Anchor::top, {20, 120}};
        layout = dotio::map_layout(application, theme, viewport, false, places);
        CHECK(layout.name_right);
        CHECK(layout.corner->right() == doctest::Approx(viewport.x - kinetra::hud::margin));
        // Restored, it is back at its own place.
        places.map_minimized = false;
        layout = dotio::map_layout(application, theme, viewport, false, places);
        CHECK(layout.corner->center().x == doctest::Approx(viewport.x / 2 + 20 * scale));
    }
}

TEST_CASE("the grips hide under the large map, behind the settings panel and with a minimized map (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(rect_of(*session, "dotio.hud.map_grip").has_value());
    CHECK(rect_of(*session, "dotio.hud.bars_grip").has_value());
    session->application().large_map = true;
    run(*session, input, camera);
    CHECK_FALSE(rect_of(*session, "dotio.hud.map_grip").has_value());
    CHECK_FALSE(rect_of(*session, "dotio.hud.bars_grip").has_value());
    session->application().large_map = false;
    input.tap(Key::control);
    run(*session, input, camera);
    CHECK_FALSE(rect_of(*session, "dotio.hud.map_grip").has_value());
    CHECK_FALSE(rect_of(*session, "dotio.hud.bars_grip").has_value());
    input.tap(Key::control);
    run(*session, input, camera);
    const auto minimize = rect_of(*session, "dotio.hud.map_minimize");
    REQUIRE(minimize.has_value());
    input.move_to(minimize->center()).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    CHECK_FALSE(rect_of(*session, "dotio.hud.map_grip").has_value());
    CHECK(rect_of(*session, "dotio.hud.bars_grip").has_value());
}

TEST_CASE("Dotio's settings panel with MY DATA and RESET HUD fits its windows (#943, #410's measure)") {
    // kinetra::SettingsOverlay::scale() sizes the panel for 228 x 420 panel pixels, so a panel
    // within that fits 1280 x 800, 1366 x 768 and every other window.
    const std::vector<std::string> sim{"WASD / ARROWS  MOVE", "HOLD CLICK  SHOOT", "MOUSE  AIM", "M  MAP"},
        debug{"GHOST CLICK  TELEPORT", "SHIFT + RIGHT CLICK  INSPECT"};
    const kinetra::ActionRow reset{"RESET HUD", [] {}, "MAP AND BARS"};
    for (const auto &data :
         {std::vector<kinetra::ActionRow>{
              {"DATA FOLDER", [] {}, "/home/someone/.local/share/kinetra-lab/profiles/default/data"}, reset},
          std::vector<kinetra::ActionRow>{
              {"EXPORT", [] {}, "TO A FILE"}, {"IMPORT", [] {}, "FROM A FILE"}, reset}}) {
        CAPTURE(data[0].label);
        for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{1366, 768}}) {
            bool statistics{}, debug_mode{}, frame_times{};
            kinetra::Accessibility accessibility;
            kinetra::SoundSettings sound;
            kinetra::SettingsOverlay overlay(kinetra_lab::settings_rows(statistics, debug_mode, frame_times,
                                                                        accessibility, sound, sim, debug,
                                                                        data),
                                             &debug_mode);
            auto camera = window(viewport);
            SyntheticInput input;
            overlay.update(input.tap(Key::control).next_frame(), camera);
            for (const auto *label : {"SIM CONTROLS", "DEBUG CONTROLS"}) {
                const auto row = kinetra_lab::settings_row(label, data.size());
                overlay.update(input.move_to(overlay.row_point(camera.viewport, row)).click().next_frame(),
                               camera);
                REQUIRE(overlay.expanded(row));
            }
            CHECK(2 * overlay.half_extent().x <= 228);
            CHECK(2 * overlay.half_extent().y <= 420);
            // On screen, within the window.
            const float scale = kinetra::SettingsOverlay::scale(viewport);
            CHECK(2 * overlay.half_extent().y * scale <= viewport.y);
        }
    }
}

// The tester's cases for step 4 of #943 (SMB-M87/Kinetra-Lab#995): written from the issue and
// the public contract, by a session that did not write the code.

TEST_CASE("every opacity a press can start from lands on 100, 70 or 40 percent and visibly changes (#943)") {
    for (int hundredths = 30; hundredths <= 100; ++hundredths) {
        const float opacity = float(hundredths) / 100;
        CAPTURE(opacity);
        const float next = dotio::next_hud_opacity(opacity);
        CHECK(
            (next == doctest::Approx(1.f) || next == doctest::Approx(0.7f) || next == doctest::Approx(0.4f)));
        CHECK(next >= dotio::least_hud_opacity);
        CHECK(std::abs(next - opacity) >= dotio::hud_opacity_step - 1e-4f);
    }
    // Many rounds of three presses come back to exactly full opacity: the steps never drift.
    float opacity = 1;
    for (int round = 0; round < 100; ++round) {
        for (int press = 0; press < 3; ++press)
            opacity = dotio::next_hud_opacity(opacity);
        REQUIRE(opacity == 1.f);
    }
}

TEST_CASE("a press on the map's opacity button only fades: it never folds, opens the large map or shoots "
          "(#943)") {
    dotio::Application application(42, dotio::Balance(dotio::Difficulty::medium));
    const auto theme = dotio::theme();
    auto camera = window();
    const dotio::HudPlaces places;
    const auto layout = dotio::map_layout(application, theme, camera.viewport, false, places);
    REQUIRE(layout.corner.has_value());
    CHECK_FALSE(overlap(layout.opacity, layout.minimize));
    kinetra::ui::FrameState state;
    SyntheticInput input;
    input.move_to(layout.opacity.center()).press_button(kinetra::MouseButton::left);
    const auto press = dotio::press_map(application, theme, input.next_frame(), camera, false, state, places);
    CHECK(press.fade);
    CHECK(press.taken);
    CHECK_FALSE(press.minimize);
    CHECK_FALSE(press.toggle);
}

TEST_CASE("a drop near the window's middle snaps the map's center to it (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto map = rect_of(*session, "dotio.hud.map");
    REQUIRE(map.has_value());
    // 5 and 4 pixels off the middle: well within the 12 panel pixels of the snap.
    const Vec2 middle = camera.viewport * 0.5f;
    drag_grip(*session, input, camera, "dotio.hud.map_grip", middle - map->center() + Vec2{5, -4});
    const auto moved = rect_of(*session, "dotio.hud.map");
    REQUIRE(moved.has_value());
    CHECK(moved->center().x == doctest::Approx(middle.x));
    CHECK(moved->center().y == doctest::Approx(middle.y));
    // The saved place shows the snapped spot in the next session.
    auto again =
        dotio::create_session(7, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    run(*again, input, camera);
    CHECK(rect_of(*again, "dotio.hud.map")->center().x == doctest::Approx(middle.x));
}

TEST_CASE("a drag past the window keeps the map and the bars inside it, below the toolbar (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    // Below the settings toolbar (kinetra::SettingsOverlay), which keeps the window's top.
    const float toolbar = kinetra::SettingsOverlay::toolbar_height;
    drag_grip(*session, input, camera, "dotio.hud.map_grip", {3000, -3000});
    drag_grip(*session, input, camera, "dotio.hud.bars_grip", {-3000, 3000});
    for (const auto card :
         {"dotio.hud.map", "dotio.hud.health", "dotio.hud.map_grip", "dotio.hud.bars_grip"}) {
        INFO(card);
        const auto rect = rect_of(*session, card);
        REQUIRE(rect.has_value());
        CHECK(inside(*rect, camera.viewport));
        CHECK(rect->top() >= toolbar - 0.01f);
    }
    // The map went into the top right corner, the bars into the bottom left: both moved and saved.
    const auto saved = dotio::saved_hud(*store);
    CHECK(saved.map.placement.has_value());
    CHECK(saved.bars.placement.has_value());
    CHECK(rect_of(*session, "dotio.hud.map")->top() == doctest::Approx(toolbar).epsilon(0.001));
}

TEST_CASE("under the large map a press where the bars' grip was closes the map and moves nothing (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &application = session->application();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto grip = rect_of(*session, "dotio.hud.bars_grip");
    const auto bars = rect_of(*session, "dotio.hud.health");
    REQUIRE(grip.has_value());
    application.large_map = true;
    run(*session, input, camera);
    input.move_to(grip->center()).press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    input.move_to(grip->center() + Vec2{300, -200});
    run(*session, input, camera, 3);
    input.release_button(kinetra::MouseButton::left);
    input.move_to(rest);
    run(*session, input, camera);
    CHECK_FALSE(application.large_map);
    CHECK(rect_of(*session, "dotio.hud.health")->corner == bars->corner);
    CHECK_FALSE(dotio::saved_hud(*store).bars.placement.has_value());
}

TEST_CASE("keys move the player while a grip is held, and a click beside the grips still shoots (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &player = session->application().simulation().get_player();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto grip = rect_of(*session, "dotio.hud.bars_grip");
    REQUIRE(grip.has_value());
    const auto start = player.body.position;
    player.cooldown = 0;
    input.move_to(grip->center()).press_button(kinetra::MouseButton::left).press(Key::d);
    run(*session, input, camera, 1);
    for (int step = 1; step <= 20; ++step) {
        input.move_to(grip->center() + Vec2{float(step) * 10, -float(step) * 5});
        run(*session, input, camera, 1);
    }
    CHECK(player.cooldown == 0);
    CHECK(player.body.position.x > start.x);
    input.release(Key::d).release_button(kinetra::MouseButton::left);
    input.move_to(rest);
    run(*session, input, camera);

    // The grip lets go of the pointer: the next press over the world is a shot again. Beside
    // the grips: the drag may have left the bars' grip or button under `rest`.
    constexpr Vec2 beside{850, 420};
    for (const auto card : {"dotio.hud.bars_grip", "dotio.hud.bars_opacity", "dotio.hud.map_grip"})
        REQUIRE_FALSE(rect_of(*session, card)->contains(beside));
    player.cooldown = 0;
    player.mana = player.max_mana;
    input.move_to(beside).press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 3);
    input.release_button(kinetra::MouseButton::left);
    CHECK(player.cooldown > 0);
}

TEST_CASE(
    "a drop near the right edge snaps the map to the HUD's own margin, where today's map stands (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const auto map = rect_of(*session, "dotio.hud.map");
    REQUIRE(map.has_value());
    REQUIRE(map->right() == doctest::Approx(camera.viewport.x - kinetra::hud::margin));
    // Down by 200 and 3 pixels left: the right edge comes back to the margin line it left.
    drag_grip(*session, input, camera, "dotio.hud.map_grip", {-3, 200});
    const auto moved = rect_of(*session, "dotio.hud.map");
    REQUIRE(moved.has_value());
    CHECK(moved->right() == doctest::Approx(camera.viewport.x - kinetra::hud::margin));
    CHECK(moved->top() == doctest::Approx(map->top() + 200).epsilon(0.001));
}

// The reviewer's cases (#995): presses held over frames, presses that do not move, and a
// second finger on a stick.

TEST_CASE(
    "a press held on the opacity buttons and on - never shoots, from its first frame to its release (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto &player = application.simulation().get_player();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    for (const auto card : {"dotio.hud.bars_opacity", "dotio.hud.map_opacity", "dotio.hud.map_minimize"}) {
        INFO(card);
        const auto button = rect_of(*session, card);
        REQUIRE(button.has_value());
        player.cooldown = 0;
        player.mana = player.max_mana;
        input.move_to(button->center()).press_button(kinetra::MouseButton::left);
        for (int frame = 0; frame < 6; ++frame) {
            run(*session, input, camera, 1);
            CHECK(player.cooldown == 0);
            CHECK_FALSE(application.large_map);
        }
        input.release_button(kinetra::MouseButton::left);
        run(*session, input, camera, 1);
        input.move_to(rest);
        run(*session, input, camera);
        CHECK(player.cooldown == 0);
    }
    // The HUD lets go when the button goes up: the next held press over the world shoots.
    player.cooldown = 0;
    player.mana = player.max_mana;
    input.press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 3);
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    CHECK(player.cooldown > 0);
}

TEST_CASE("a press on the bars' grip that does not move saves nothing, with the mouse or a finger, with the "
          "sticks shown or not (#943)") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        auto camera = window();
        auto session =
            dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
        SyntheticInput input;
        input.move_to(rest);
        if (touch)
            input.touch_tap(9, rest);
        run(*session, input, camera);
        REQUIRE(session->device() == (touch ? kinetra::Device::touch : kinetra::Device::none));
        const auto bars = rect_of(*session, "dotio.hud.health");
        const auto grip = rect_of(*session, "dotio.hud.bars_grip");
        REQUIRE(grip.has_value());
        // Held for a few frames, then let go where it went down, by the device of the mode: a
        // mouse press would hide the sticks and move the bars back bottom left.
        if (touch) {
            input.touch_down(1, grip->center());
            run(*session, input, camera, 4);
            input.touch_up(1);
            run(*session, input, camera);
        } else {
            input.move_to(grip->center()).press_button(kinetra::MouseButton::left);
            run(*session, input, camera, 4);
            input.release_button(kinetra::MouseButton::left);
            run(*session, input, camera, 1);
            input.move_to(rest);
            run(*session, input, camera);
        }
        CHECK_FALSE(store->read(dotio::hud_entry).has_value());
        CHECK(rect_of(*session, "dotio.hud.health")->corner == bars->corner);
    }
}

TEST_CASE("a finger on the move stick still moves the player while another drags the bars' grip (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &world = session->application().simulation();
    auto &player = world.get_player();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    SyntheticInput input;
    input.touch_tap(9, {640, 200});
    run(*session, input, camera);
    auto controls = dotio::touch_controls();
    controls.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, camera.viewport);
    const auto move = controls.states()[0];
    const auto grip = rect_of(*session, "dotio.hud.bars_grip");
    REQUIRE(grip.has_value());
    // The grip stands beside the stick, not on it.
    CHECK(grip->left() >= move.center.x + move.radius - 0.01f);

    input.touch_down(2, move.center);
    run(*session, input, camera, 1);
    input.touch_move(2, move.center + Vec2{move.radius, 0});
    run(*session, input, camera, 1);
    const auto start = player.body.position + world.world_offset();
    player.cooldown = 0;
    input.touch_down(3, grip->center());
    run(*session, input, camera, 1);
    for (int step = 1; step <= 10; ++step) {
        input.touch_move(3, grip->center() + Vec2{0, -20.f * float(step)});
        session->advance(dotio::Application::tick_seconds, input.next_frame(), camera);
    }
    const auto walked = player.body.position + world.world_offset() - start;
    CHECK_MESSAGE(walked.x > 0, "the move stick's finger must keep moving the player during a grip's drag");
    CHECK(player.cooldown == 0);
    input.touch_up(3).touch_up(2);
    run(*session, input, camera);
}

TEST_CASE("a drag of the bars' grip runs on across the open inspector and drops beyond it (#943)") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto camera = window();
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    auto &application = session->application();
    auto &player = application.simulation().get_player();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    // The inspector on the active enemy nearest the player, once one has come.
    const auto at = player.body.position;
    const dotio::Enemy *nearest = nullptr;
    for (int wait = 0; wait < 600 && !nearest; ++wait) {
        run(*session, input, camera, 1);
        for (const auto &enemy : application.simulation().get_enemies())
            if (enemy.is_active && (!nearest || kinetra::length(enemy.body.position - at) <
                                                    kinetra::length(nearest->body.position - at)))
                nearest = &enemy;
    }
    REQUIRE(nearest != nullptr);
    application.select_enemy(dotio::to_world(nearest->body.position));
    run(*session, input, camera, 1);
    const auto panel = rect_of(*session, "dotio.inspector.panel");
    const auto grip = rect_of(*session, "dotio.hud.bars_grip");
    REQUIRE(panel.has_value());
    REQUIRE(grip.has_value());
    REQUIRE_FALSE(panel->contains(grip->center()));

    // Down on the grip, over the inspector's middle, then below it.
    const Vec2 over = panel->center();
    const Vec2 beyond{panel->center().x, panel->bottom() + 120};
    player.cooldown = 0;
    player.mana = player.max_mana;
    input.move_to(grip->center()).press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    for (int step = 1; step <= 4; ++step) {
        input.move_to(grip->center() + (over - grip->center()) * (float(step) / 4));
        run(*session, input, camera, 1);
    }
    const auto held = rect_of(*session, "dotio.hud.bars_grip");
    REQUIRE(held.has_value());
    // The bars stay inside the window, so the grip may stand left of the pointer, but at its
    // height and not back at its start.
    CHECK_MESSAGE(std::abs(held->center().y - over.y) < 40,
                  "the grip follows the pointer over the inspector");
    input.move_to(beyond);
    run(*session, input, camera, 1);
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(player.cooldown == 0);
    CHECK(dotio::saved_hud(*store).bars.placement.has_value());
    const auto dropped = rect_of(*session, "dotio.hud.bars_grip");
    REQUIRE(dropped.has_value());
    CHECK(dropped->top() > panel->bottom());
    CHECK(std::abs(dropped->center().y - beyond.y) < 40);
}
