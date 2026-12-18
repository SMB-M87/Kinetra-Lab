// Window-free tests of Dotio's minimap (#489): where its panels sit, what each style shows, and
// what a press, M and a click do through the session.
#include "dotio/application.h"
#include "dotio/presentation/hud_file.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/theme.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/placement.h>

#include <doctest/doctest.h>

#include <algorithm>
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
    CHECK(again->left() == doctest::Approx(map->left()));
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
