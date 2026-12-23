#include "dotio/picking.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/replay_file.h"
#include "dotio/presentation/replay_studio.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/theme.h"
#include "dotio/replay.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_reader.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using dotio::to_world;
using kinetra::Camera2D;
using kinetra::Color;
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::Runtime;
using kinetra::SceneCamera;
using kinetra::SceneView;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::pixel_at;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;
namespace ui = kinetra::ui;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr double frame_seconds = dotio::Application::tick_seconds;
using Picture = std::vector<std::uint8_t>;
using Pixel = std::array<std::uint8_t, 4>;

bool shows(Pixel pixel, Color color) {
    const std::array wanted{color.r, color.g, color.b};
    for (std::size_t i = 0; i < wanted.size(); ++i)
        if (std::abs(int(pixel[i]) - int(std::lround(std::min(1.f, wanted[i]) * 255))) > 2)
            return false;
    return true;
}

Pixel drawn_at(Runtime &runtime, Vec2 pixel) {
    return runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
}

void toggle(dotio::Layers &layers, dotio::Layer layer) {
    layers.toggle(layer);
    if (const auto parent = dotio::parent_layer(layer); parent != layer && !layers.selected(parent))
        layers.toggle(parent);
}

struct Played {
    std::shared_ptr<kinetra_lab::GuideMemory> memory =
        kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "dotio");
    std::unique_ptr<dotio::Session> session;
    SyntheticInput input;
    Camera2D camera;

    explicit Played(Vec2 viewport, SceneView view = {},
                    dotio::Difficulty difficulty = dotio::Difficulty::legendary) {
        memory->view = view;
        session = dotio::create_session(42, static_cast<std::size_t>(difficulty), memory);
        session->run_every_due_tick();
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        run(1);
    }
    dotio::Application &application() const { return session->application(); }
    dotio::Simulation &world() const { return application().simulation(); }
    SceneView view() const { return memory->view; }
    void run(int frames, double elapsed = frame_seconds) {
        for (int i = 0; i < frames; ++i)
            session->advance(elapsed, input.next_frame(), camera);
    }
    void click(Vec2 pixel, MouseButton button = MouseButton::left, double elapsed = 0) {
        input.move_to(pixel).click(button);
        run(1, elapsed);
    }
    Picture picture(Runtime &runtime) {
        runtime.camera = camera;
        session->render(runtime);
        camera = runtime.camera;
        return runtime.reader().frame().rgba;
    }
    std::optional<ui::Rect> explained(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card)
                return entry.rect;
        return std::nullopt;
    }
    void clear_enemies() const {
        for (auto &enemy : world().get_enemies())
            enemy.is_active = false;
    }
    void fight(int frames) {
        for (int frame = 0; frame < frames && !world().round_over(); ++frame) {
            const std::array directions{Key::d, Key::w, Key::a, Key::s};
            const auto key = directions[std::size_t(frame / 40) % directions.size()];
            input.press(key);
            run(1);
            input.release(key);
        }
    }
    void die() {
        for (int frame = 0; frame < 60 * 120 && !world().round_over(); ++frame)
            run(1);
        REQUIRE(world().round_over());
        for (int frame = 0; frame < 600 && !session->end_screen(); ++frame)
            run(1);
        REQUIRE(session->end_screen());
        run(60);
    }
    void open_studio() {
        const auto watch = explained(dotio::studio_card);
        REQUIRE(watch);
        input.move_to(watch->center());
        run(1);
        input.click();
        run(2);
        REQUIRE(explained(dotio::studio_bar_card));
    }
};

std::vector<Vec2> open_floor(const Played &played, SceneView view) {
    std::vector<Vec2> points;
    const auto &player = played.world().get_player();
    for (int turn = 0; turn < 16; ++turn)
        for (const float reach : {60.f, 140.f, 220.f}) {
            const Vec2 local =
                player.body.position + kinetra::rotated(Vec2{reach, 0}, 0.3f + float(turn) * 0.3927f);
            const Vec2 pixel = pixel_at(played.camera, view, to_world(local));
            const auto pointed = dotio::pointed_at(played.world(), SceneCamera{played.camera, view}, pixel);
            const auto cell = kinetra::grid_cell(local, dotio::Grid::cell_size);
            if (in_window(played.camera, pixel) && !played.world().terrain_cell(cell.row, cell.column) &&
                kinetra::distance(pointed.at, to_world(local)) < 0.01f)
                points.push_back(to_world(local));
        }
    return points;
}

Picture cropped(const Picture &picture, Vec2 window, ui::Rect area) {
    Picture inside;
    const auto wide = std::size_t(window.x);
    for (int y = int(std::ceil(area.top())); y < int(area.bottom()); ++y)
        for (int x = int(std::ceil(area.left())); x < int(area.right()); ++x)
            for (std::size_t part = 0; part < 3; ++part)
                inside.push_back(picture[(std::size_t(y) * wide + std::size_t(x)) * 4 + part]);
    return inside;
}

std::optional<ui::Rect> changed_area(const Picture &before, const Picture &after, Vec2 window) {
    REQUIRE(before.size() == after.size());
    std::optional<kinetra::Aabb> area;
    const auto wide = std::size_t(window.x);
    for (std::size_t i = 0; i < before.size(); i += 4) {
        if (std::equal(before.begin() + std::ptrdiff_t(i), before.begin() + std::ptrdiff_t(i) + 3,
                       after.begin() + std::ptrdiff_t(i)))
            continue;
        const std::size_t at = i / 4, column = at % wide, row = at / wide;
        const Vec2 pixel{float(column), float(row)};
        const kinetra::Aabb here{pixel, pixel + Vec2{1, 1}};
        area = area ? area->merged(here) : here;
    }
    if (!area)
        return std::nullopt;
    return ui::Rect{area->min, area->max - area->min};
}

bool changed_near(const Picture &before, const Picture &after, Vec2 window, Vec2 pixel) {
    for (int y = int(pixel.y) - 1; y <= int(pixel.y) + 1; ++y)
        for (int x = int(pixel.x) - 1; x <= int(pixel.x) + 1; ++x) {
            const std::size_t at = (std::size_t(y) * std::size_t(window.x) + std::size_t(x)) * 4;
            if (!std::equal(before.begin() + std::ptrdiff_t(at), before.begin() + std::ptrdiff_t(at) + 3,
                            after.begin() + std::ptrdiff_t(at)))
                return true;
        }
    return false;
}

kinetra::SettingsOverlay settings_for(dotio::Application &application) {
    static kinetra::Accessibility accessibility;
    static kinetra::SoundSettings sound;
    return kinetra::SettingsOverlay(kinetra_lab::settings_rows(application.statistics, application.debug,
                                                               application.frame_times, accessibility, sound,
                                                               {}, {}, {}),
                                    &application.debug);
}

std::optional<Vec2> fired_along(Played &played, Vec2 pixel) {
    auto &player = played.world().get_player();
    for (auto &bolt : played.world().get_bolts())
        bolt.is_active = false;
    player.cooldown = 0;
    player.mana = player.max_mana;
    player.body.velocity = {};
    played.click(pixel, MouseButton::left, frame_seconds);
    for (const auto &bolt : played.world().get_bolts())
        if (bolt.is_active)
            return bolt.body.velocity;
    return std::nullopt;
}
}

TEST_CASE("a visit to the other views changes neither Dotio's 2D pictures nor its run") {
    for (const Vec2 window : {desktop, phone}) {
        CAPTURE(window.x);
        Runtime runtime("Dotio round trip", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        Played stayed(window), visited(window);
        const auto compare = [&](std::string_view screen, bool world_shown = true) {
            CAPTURE(screen);
            const auto before = stayed.picture(runtime);
            CHECK(visited.picture(runtime) == before);
            for (const auto &[name, view] : tilted_views) {
                CAPTURE(name);
                visited.memory->view = view;
                CHECK((visited.picture(runtime) != before) == world_shown);
            }
            visited.memory->view = {};
            CHECK(visited.picture(runtime) == before);
        };
        const auto both = [&](const auto &act) {
            act(stayed);
            act(visited);
        };
        const auto while_away = [&](const auto &act) {
            act(stayed);
            visited.memory->view = tilted_views[1].view;
            act(visited);
            visited.memory->view = {};
        };
        compare("start");
        while_away([](Played &played) { played.fight(150); });
        both([](Played &played) { played.run(1); });
        compare("played");
        both([](Played &played) {
            played.input.tap(Key::m);
            played.run(2);
        });
        compare("large map");
        both([](Played &played) {
            played.input.tap(Key::m);
            played.application().debug = played.application().invulnerable = true;
            for (std::size_t i = 0; i < dotio::layer_count; ++i)
                if (!played.application().layers.selected(dotio::Layer(i)))
                    played.application().layers.toggle(dotio::Layer(i));
        });
        for (const float zoom : {dotio::debug_zoom_limits.minimum, 9.f, dotio::debug_zoom_limits.maximum}) {
            CAPTURE(zoom);
            both([zoom](Played &played) {
                played.camera.pixels_per_unit = zoom;
                played.run(3);
            });
            compare("every layer");
        }
        both([](Played &played) {
            played.application().debug = played.application().invulnerable = false;
            played.run(1);
        });
        while_away([](Played &played) { played.fight(90); });
        CHECK(stayed.application().fingerprint() == visited.application().fingerprint());
    }
}

TEST_CASE("a visit to the other views changes neither Dotio's killcam nor its REPLAYS in 2D") {
    Runtime runtime("Dotio replays round trip", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    Played stayed(desktop), visited(desktop);
    const auto compare = [&](std::string_view screen) {
        CAPTURE(screen);
        const auto before = stayed.picture(runtime);
        CHECK(visited.picture(runtime) == before);
        for (const auto &[name, view] : tilted_views) {
            CAPTURE(name);
            visited.memory->view = view;
            CHECK(visited.picture(runtime) != before);
        }
        visited.memory->view = {};
        CHECK(visited.picture(runtime) == before);
    };
    for (auto *played : {&stayed, &visited}) {
        played->fight(200);
        played->die();
    }
    compare("killcam");
    for (auto *played : {&stayed, &visited})
        played->open_studio();
    compare("studio");
    stayed.run(45);
    visited.memory->view = tilted_views[1].view;
    visited.run(45);
    visited.memory->view = {};
    compare("studio later");
}

TEST_CASE("one seed and one input give one run of Dotio in every view") {
    std::vector<std::uint64_t> fingerprints;
    std::vector<int> bolts;
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Runtime runtime("Dotio one run", int(phone.x), int(phone.y));
        runtime.reader().read_back(true);
        Played played(phone, view, dotio::Difficulty::easy);
        played.input.touch_tap(1, {200, 300});
        played.run(2);
        auto layout = dotio::touch_controls();
        layout.read(SyntheticInput{}.next_frame(), dotio::bindings(), {}, phone);
        const auto move = layout.states()[0], fire = layout.states()[1];
        played.input.touch_down(1, move.center).touch_down(2, fire.center);
        played.run(1);
        for (int frame = 0; frame < 600; ++frame) {
            const int turn = frame / 30;
            const Vec2 turned = kinetra::rotated(Vec2{0.9f, 0}, float(turn));
            played.input.touch_move(1, move.center + turned * move.radius);
            played.input.touch_move(2, fire.center - turned * fire.radius);
            played.run(1);
            if (frame % 60 == 0)
                played.picture(runtime);
        }
        fingerprints.push_back(played.application().fingerprint());
        bolts.push_back(int(played.world().bolts_shot()));
    }
    CHECK(bolts[0] > 3);
    CHECK(bolts[1] == bolts[0]);
    CHECK(bolts[2] == bolts[0]);
    CHECK(fingerprints[1] == fingerprints[0]);
    CHECK(fingerprints[2] == fingerprints[0]);
}

TEST_CASE("a Dotio shot over open floor goes to the point at body height under the pointer in every view") {
    Runtime runtime("Dotio aim", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        played.application().invulnerable = played.application().debug = true;
        int shots = 0;
        for (const Vec2 target : open_floor(played, view)) {
            const auto start = to_world(played.world().get_player().body.position);
            const SceneCamera eye{played.camera, view};
            const Vec2 pixel = pixel_at(played.camera, view, target, dotio::solid_height::enemy);
            const Vec2 floor = eye.ground(pixel);
            if (!in_window(played.camera, pixel) ||
                kinetra::distance(dotio::pointed_at(played.world(), eye, pixel).at, floor) > 0.01f)
                continue;
            const auto velocity = fired_along(played, pixel);
            REQUIRE(velocity);
            CHECK(std::abs(kinetra::signed_angle(target - start, kinetra::flip_y(*velocity))) < 0.02f);
            ++shots;
        }
        CHECK(shots >= 5);
    }
}

TEST_CASE("a Dotio shot at the visible top or side of an enemy goes through that enemy") {
    Runtime runtime("Dotio aim at a body", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.application().invulnerable = played.application().debug = true;
        int shots = 0;
        for (const Vec2 target : open_floor(played, view)) {
            if (kinetra::distance(target, to_world(played.world().get_player().body.position)) < 5)
                continue;
            played.clear_enemies();
            auto &enemy = dotio::testing::wake(played.world(), 0, dotio::from_world(target));
            enemy.frozen = true;
            for (const float height : {dotio::standing_height(enemy), 0.5f}) {
                CAPTURE(height);
                const Vec2 front = height < 1 ? Vec2{0, -dotio::world_length(enemy.body.radius)} : Vec2{};
                const Vec2 pixel = pixel_at(played.camera, view, target + front * 0.98f, height);
                if (dotio::pointed_at(played.world(), SceneCamera{played.camera, view}, pixel).enemy !=
                    std::size_t{0})
                    continue;
                const auto start = played.world().get_player().body.position;
                const auto velocity = fired_along(played, pixel);
                REQUIRE(velocity);
                const Vec2 along = kinetra::normalized(*velocity);
                const Vec2 to_enemy = enemy.body.position - start;
                CHECK(kinetra::dot(along, to_enemy) > 0);
                CHECK(std::abs(kinetra::cross(along, to_enemy)) <= enemy.body.radius + 1);
                ++shots;
            }
        }
        CHECK(shots >= 6);
    }
}

TEST_CASE("Ghost teleports to the floor point under the pointer in every view, never onto a wall") {
    Runtime runtime("Dotio teleport", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        auto &application = played.application();
        application.debug = application.ghost = application.invulnerable = true;
        played.world().get_ghost().body.position = played.world().get_player().body.position;
        played.run(1);
        const auto &world = played.world();
        int moved = 0;
        for (const Vec2 target : open_floor(played, view)) {
            auto &player = application.simulation().get_player();
            if (!application.teleport_clear(dotio::from_world(target), player.body.radius))
                continue;
            const Vec2 wanted = dotio::from_world(target) + world.world_offset();
            const auto home = player.body.position + world.world_offset();
            played.click(pixel_at(played.camera, view, target));
            CHECK(kinetra::distance(player.body.position + world.world_offset(), wanted) < 0.05f);
            player.body.position = home - world.world_offset();
            player.body.velocity = {};
            ++moved;
        }
        CHECK(moved >= 3);
        int refused = 0;
        const auto stood = application.simulation().get_player().body.position + world.world_offset();
        for (int row = 0; row < 155; ++row)
            for (int column = 0; column < 155; ++column) {
                const Vec2 center = to_world(dotio::Grid::center_of({row, column}));
                const float height = view.mode == kinetra::ViewMode::flat ? 0 : dotio::solid_height::wall;
                const ui::Rect clear{{450, 150}, {400, 450}};
                const auto pixel =
                    SceneCamera{played.camera, view}.screen(kinetra::at_height(center, height));
                if (!pixel || !clear.contains(*pixel) || !world.terrain_cell(row, column))
                    continue;
                played.click(*pixel);
                ++refused;
            }
        CHECK(refused >= 3);
        CHECK(application.simulation().get_player().body.position + world.world_offset() == stood);
    }
}

TEST_CASE("shift and right-click select the Dotio enemy whose top is drawn under the pointer, in a crowd") {
    Runtime runtime("Dotio selection", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        std::size_t slot = 0;
        const auto floor = open_floor(played, view);
        REQUIRE_FALSE(floor.empty());
        for (int row = 0; row < 3; ++row)
            for (int column = 0; column < 3; ++column)
                dotio::testing::wake(played.world(), slot++,
                                     dotio::from_world(floor.front()) +
                                         Vec2{float(column) * 41, float(row) * 41});
        for (std::size_t wanted = 0; wanted < slot; ++wanted) {
            CAPTURE(wanted);
            const auto &enemy = played.world().get_enemies()[wanted];
            const float height = view.mode == kinetra::ViewMode::flat ? 0 : dotio::standing_height(enemy);
            played.application().clear_selected_enemy();
            played.input.press(Key::shift);
            played.click(pixel_at(played.camera, view, to_world(enemy.body.position), height),
                         MouseButton::right);
            played.input.release(Key::shift);
            CHECK(played.application().selected_enemy() == &enemy);
        }
    }
}

TEST_CASE("a Dotio enemy's glyph and the player stay visible behind a wall") {
    Runtime runtime("Dotio behind a wall", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        auto &world = played.world();
        const auto cell = dotio::Grid::cell_of(world.get_player().body.position);
        int behind = 0;
        for (int row = cell.row - 8; row <= cell.row + 8; ++row)
            for (int column = cell.column - 10; column <= cell.column + 10; ++column) {
                if (world.terrain_cell(row, column) || !world.terrain_cell(row + 1, column))
                    continue;
                const Vec2 local = dotio::Grid::center_of({row, column}) + Vec2{0, 29.5f};
                auto &enemy = dotio::testing::wake(world, 0, local);
                dotio::testing::enter(enemy, dotio::testing::AiState::kamikaze);
                const auto &body = world.get_player().body;
                const Vec2 center =
                    pixel_at(played.camera, view, to_world(local), dotio::standing_height(enemy) + 0.03f);
                if (!in_window(played.camera, center) ||
                    kinetra::distance(local, body.position) < 3 * body.radius ||
                    std::ranges::any_of(world.get_objects(), [&](const auto &crate) {
                        return kinetra::distance(crate.body.position, local) < 100;
                    }))
                    continue;
                CAPTURE(row);
                CAPTURE(column);
                runtime.camera = played.camera;
                dotio::render_world(runtime, played.application(), view);
                runtime.end();
                const float radius = dotio::world_length(enemy.body.radius);
                const auto top_at = [&](Vec2 offset, float height) {
                    return drawn_at(runtime,
                                    pixel_at(played.camera, view, to_world(local) + offset * radius, height));
                };
                const float top = dotio::standing_height(enemy);
                for (const Vec2 side : {Vec2{0.7f, 0}, Vec2{-0.7f, 0}, Vec2{0.6f, -0.5f}, Vec2{-0.6f, -0.5f}})
                    if (in_window(played.camera, pixel_at(played.camera, view, to_world(local) + side, top)))
                        CHECK(shows(top_at(side, top), enemy.state_traits().color));
                CHECK(shows(top_at({0, 0.2f}, top + 0.03f), dotio::state_color::floor));
                ++behind;
            }
        CHECK(behind >= 5);
    }
}

TEST_CASE("Dotio's walls fill the window to its edges at every zoom in every view") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Dotio walls", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        runtime.renderer().smooth_edges(false);
        for (const auto &[name, view] : scene_views) {
            std::array<int, 4> at_edge{};
            for (const float zoom : {dotio::debug_zoom_limits.minimum, 6.f, dotio::zoom_limits.minimum,
                                     dotio::zoom_limits.maximum}) {
                CAPTURE(window.x);
                CAPTURE(name);
                CAPTURE(zoom);
                Played played(window, view);
                played.clear_enemies();
                played.camera.pixels_per_unit = zoom;
                auto &world = played.world();
                runtime.camera = played.camera;
                dotio::render_world(runtime, played.application(), view);
                runtime.end();
                const auto corner = world.window_corner();
                const SceneCamera eye{played.camera, view};
                const Vec2 player = to_world(world.get_player().body.position);
                int wrong = 0;
                const float edge = std::max(0.12f * window.y, 2.5f * zoom);
                for (float y = 1; y < window.y; y += 3)
                    for (float x = 1; x < window.x; x += 3) {
                        const Vec2 pixel{x, y};
                        const bool near_edge =
                            y < edge || x < edge || y > window.y - edge || x > window.x - edge;
                        if (!near_edge)
                            continue;
                        const auto seen = dotio::pointed_at(played.world(), eye, pixel + Vec2{0.5f, 0.5f});
                        const auto cell =
                            kinetra::grid_cell(dotio::from_world(seen.at), dotio::Grid::cell_size);
                        const Vec2 center = to_world(dotio::Grid::center_of({cell.row, cell.column}));
                        const Vec2 off = seen.at - center;
                        if (!world.terrain_cell(cell.row, cell.column) || std::abs(off.x) > 1.9f ||
                            std::abs(off.y) > 1.9f || kinetra::distance(center, player) < 6)
                            continue;
                        if (!shows(drawn_at(runtime, pixel),
                                   dotio::wall_color(cell.row + corner.row, cell.column + corner.column))) {
                            ++wrong;
                            continue;
                        }
                        at_edge[0] += y < edge;
                        at_edge[1] += y > window.y - edge;
                        at_edge[2] += x < edge;
                        at_edge[3] += x > window.x - edge;
                    }
                CHECK(wrong == 0);
                if (zoom < dotio::zoom_limits.minimum)
                    for (const int found : at_edge)
                        CHECK(found > 0);
            }
            for (const int found : at_edge)
                CHECK(found > 100);
        }
    }
}

TEST_CASE("every debug layer of Dotio draws in every view, alone and together") {
    for (const Vec2 window : {desktop, phone}) {
        Runtime runtime("Dotio layers", int(window.x), int(window.y));
        runtime.reader().read_back(true);
        Played played(window);
        played.application().debug = played.application().invulnerable = true;
        played.application().layers.toggle(dotio::Layer::all_bodies);
        played.application().layers.toggle(dotio::Layer::aids);
        played.fight(240);
        auto &world = played.world();
        for (std::size_t slot = 0; slot < 5; ++slot) {
            const auto floor = open_floor(played, {});
            REQUIRE(floor.size() > 5);
            auto &enemy = dotio::testing::wake(world, slot, dotio::from_world(floor[slot]));
            dotio::testing::enter(enemy, static_cast<dotio::testing::AiState>(slot));
            enemy.body.velocity = {60, 20};
        }
        const auto drawn = [&](SceneView view, const dotio::Layers &layers) {
            played.application().layers = layers;
            runtime.camera = played.camera;
            dotio::render_world(runtime, played.application(), view);
            runtime.end();
            return runtime.reader().frame().rgba;
        };
        for (const auto &[name, view] : scene_views) {
            CAPTURE(name);
            const auto bare = drawn(view, {});
            auto every = dotio::Layers{};
            for (std::size_t i = 0; i < dotio::layer_count; ++i) {
                CAPTURE(i);
                dotio::Layers one;
                toggle(one, dotio::Layer(i));
                CHECK_NOTHROW(drawn(view, one));
                if (!every.selected(dotio::Layer(i)))
                    every.toggle(dotio::Layer(i));
            }
            for (const auto layer : {dotio::Layer::velocity, dotio::Layer::collision_shapes,
                                     dotio::Layer::active_agents, dotio::Layer::ai_states}) {
                dotio::Layers one;
                toggle(one, layer);
                CHECK(drawn(view, one) != bare);
            }
            CHECK(drawn(view, every) != bare);
        }
    }
}

TEST_CASE("a Dotio enemy outside the window writes no state name, wherever it stands") {
    Runtime runtime("Dotio labels", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.application().debug = true;
        dotio::Layers names;
        names.toggle(dotio::Layer::ai_states);
        played.application().layers = names;
        const auto drawn = [&] {
            runtime.camera = played.camera;
            dotio::render_world(runtime, played.application(), view);
            runtime.end();
            return runtime.reader().frame().rgba;
        };
        played.clear_enemies();
        const auto empty = drawn();
        const Vec2 player = played.world().get_player().body.position;
        int outside = 0, inside = 0;
        for (const float reach : {200.f, 900.f, 2500.f, 6000.f})
            for (int turn = 0; turn < 8; ++turn) {
                const Vec2 local = player + kinetra::rotated(Vec2{reach, 0}, float(turn) * 0.7854f);
                const auto &enemy = dotio::testing::wake(played.world(), 0, local);
                const auto pixel = SceneCamera{played.camera, view}.screen(
                    kinetra::at_height(to_world(local), dotio::standing_height(enemy)));
                const ui::Rect around{{-120, -120}, desktop + Vec2{240, 240}};
                CAPTURE(reach);
                CAPTURE(turn);
                if (pixel && !around.contains(*pixel)) {
                    CHECK(drawn() == empty);
                    ++outside;
                } else if (!pixel) {
                    CHECK(drawn() == empty);
                    ++outside;
                } else if (in_window(played.camera, *pixel)) {
                    CHECK(drawn() != empty);
                    ++inside;
                }
                played.clear_enemies();
            }
        CHECK(outside >= 10);
        CHECK(inside >= 4);
    }
}

TEST_CASE("Dotio's killcam draws inside its frame in every view, and in each view another picture") {
    Runtime runtime("Dotio killcam frame", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    Played played(desktop);
    played.fight(200);
    const ui::Rect view_rect{{300, 200}, {640, 360}};
    std::vector<Picture> pictures;
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        constexpr Color outside{1, 0, 1};
        runtime.camera = played.camera;
        runtime.begin(outside);
        const kinetra::Input none = SyntheticInput{}.next_frame();
        ui::FrameState state;
        const auto theme = dotio::theme();
        ui::Frame frame(none, theme, 1, state, &runtime);
        dotio::draw_killcam(frame, view_rect, played.application(), played.camera, 0.5, view);
        runtime.end();
        int leaked = 0, untouched = 0;
        for (int y = 0; y < int(desktop.y); y += 2)
            for (int x = 0; x < int(desktop.x); x += 2) {
                const Vec2 pixel{float(x), float(y)};
                const bool drawn = !shows(drawn_at(runtime, pixel), outside);
                leaked += drawn && !view_rect.contains(pixel);
                untouched += !drawn && view_rect.contains(pixel);
            }
        CHECK(leaked == 0);
        CHECK(untouched == 0);
        pictures.push_back(runtime.reader().frame().rgba);
    }
    CHECK(pictures[0] != pictures[1]);
    CHECK(pictures[1] != pictures[2]);
}

TEST_CASE("a Dotio run played and kept in 3D plays back equal in every view") {
    Runtime runtime("Dotio replay across views", int(desktop.x), int(desktop.y));
    Played played(desktop, tilted_views[1].view);
    played.input.move_to({900, 300}).press_button(MouseButton::left);
    played.fight(240);
    played.input.release_button(MouseButton::left);
    played.die();
    CHECK(played.world().bolts_shot() > 3);
    const auto kept =
        dotio::list_replays(*played.memory->store, dotio::load_records(*played.memory->store).book);
    REQUIRE_FALSE(kept.empty());
    const auto text = played.memory->store->read(kept.front().entry);
    REQUIRE(text);
    std::vector<std::uint64_t> ends;
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        auto opening = dotio::open_replay(*text);
        REQUIRE(opening.replay);
        dotio::ReplayStudio studio(std::move(*opening.replay));
        Camera2D camera;
        camera.viewport = desktop;
        SyntheticInput input;
        for (int frame = 0; frame < 60 * 200 && !studio.player().finished(); ++frame) {
            studio.advance(frame_seconds, input.next_frame(), camera, view);
            if (frame % 120 == 0) {
                runtime.camera = camera;
                studio.render(runtime, view);
                runtime.end();
            }
        }
        CHECK(studio.player().finished());
        CHECK_FALSE(studio.player().divergence());
        CHECK(studio.player().tick() > 240);
        ends.push_back(studio.player().shown().fingerprint());
    }
    CHECK(ends[1] == ends[0]);
    CHECK(ends[2] == ends[0]);
}

TEST_CASE("dragging the picture of a Dotio replay keeps the floor point under the pointer in every view") {
    Runtime runtime("Dotio replay drag", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.fight(120);
        played.die();
        played.open_studio();
        played.input.tap(Key::space);
        played.run(2);
        Vec2 at{640, 480};
        played.input.move_to(at).press_button(MouseButton::left);
        played.run(1);
        played.input.move_to(at += {12, 0});
        played.run(1);
        const Vec2 held = SceneCamera{played.camera, view}.ground(at);
        for (const Vec2 step : {Vec2{40, -60}, Vec2{-90, -30}, Vec2{10, 110}}) {
            played.input.move_to(at += step);
            played.run(1);
            CHECK(kinetra::distance(SceneCamera{played.camera, view}.ground(at), held) < 0.02f);
        }
    }
}

TEST_CASE("Dotio's map frames the visible floor and marks the enemies on the screen in every view") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        dotio::Application application(42);
        Camera2D camera;
        camera.viewport = desktop;
        camera.pixels_per_unit = dotio::initial_zoom;
        application.advance(frame_seconds, {}, camera);
        const auto theme = dotio::theme();
        const Vec2 player = application.simulation().get_player().body.position;
        for (std::size_t slot = 0; slot < application.simulation().get_enemies().get_size(); ++slot)
            application.simulation().get_enemies()[slot].is_active = false;
        const auto content = [&] {
            return dotio::map_content(application, theme, camera, false, dotio::map_style, view);
        };
        const auto frame = content().camera;
        REQUIRE(frame);
        const SceneCamera eye{camera, view};
        const auto corner = [&](Vec2 share) {
            const Vec2 point = eye.ground({share.x * desktop.x, share.y * desktop.y});
            return kinetra::Aabb{point, point};
        };
        const auto floor =
            corner({0, 0}).merged(corner({1, 0})).merged(corner({0, 1})).merged(corner({1, 1}));
        CHECK(kinetra::distance(frame->min, floor.min) < 0.01f);
        CHECK(kinetra::distance(frame->max, floor.max) < 0.01f);
        int shown = 0;
        for (int row = -9; row <= 9; ++row)
            for (int column = -9; column <= 9; ++column) {
                const Vec2 local = player + Vec2{float(column) * 97 + 7, float(row) * 91 + 7};
                dotio::testing::wake(application.simulation(), 0, local);
                const auto pixel = SceneCamera{camera, view}.screen(kinetra::at_height(to_world(local), 0));
                const bool seen = pixel && in_window(camera, *pixel);
                CHECK(content().marks.size() == (seen ? 2 : 1));
                shown += seen;
            }
        CHECK(shown > 20);
        CHECK(shown < 19 * 19);
    }
}

TEST_CASE("Dotio's map marks the ally on the screen, and no cage, in every view (#480)") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        dotio::Application application(42);
        Camera2D camera;
        camera.viewport = desktop;
        camera.pixels_per_unit = dotio::initial_zoom;
        application.advance(frame_seconds, {}, camera);
        const auto theme = dotio::theme();
        auto &world = application.simulation();
        const auto marks = [&] {
            return dotio::map_content(application, theme, camera, false, dotio::map_style, view).marks;
        };
        const Vec2 home = world.get_player().body.position;
        world.get_player().body.position = world.cages().all().front().position;
        application.advance(0, {}, camera);
        CHECK(marks().size() == 1);
        world.get_player().body.position = home;
        application.advance(0, {}, camera);
        world.ally().free(home + Vec2{120, 0});
        REQUIRE(marks().size() == 2);
        CHECK(marks().front().color.g == dotio::ally_color::ally.g);
        world.ally().body.position = home + Vec2{0, 1500};
        CHECK(marks().size() == 1);
        world.ally().body.position = home;
        world.ally().leave();
        CHECK(marks().size() == 1);
    }
}

TEST_CASE("Dotio's moment text keeps clear of the drawn player in every view") {
    for (const Vec2 window : {desktop, phone, Vec2{844, 390}})
        for (const auto &[name, view] : scene_views) {
            CAPTURE(window.x);
            CAPTURE(name);
            Played played(window, view);
            const auto theme = dotio::theme();
            constexpr float text_width = 90;
            const auto place = dotio::moment_text_layout(played.application(), theme, played.camera,
                                                         text_width, false, nullptr, {}, view);
            const Vec2 player =
                pixel_at(played.camera, view, to_world(played.world().get_player().body.position),
                         view.mode == kinetra::ViewMode::flat ? 0 : 1.2f);
            const float radius = played.camera.pixels_per_unit * 0.8f;
            CHECK(place.center.y + 7 * place.scale / 2 < player.y - radius / 2);
        }
}

TEST_CASE("the enemy drawn under the pointer is the one Dotio points at, also between two ticks") {
    enum class Follows { player, enemy, ghost };
    Runtime runtime("Dotio drawn and pointed", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : tilted_views)
        for (const auto follows : {Follows::player, Follows::enemy, Follows::ghost}) {
            CAPTURE(name);
            CAPTURE(int(follows));
            Played played(desktop, view);
            auto &application = played.application();
            application.debug = application.invulnerable = true;
            for (std::size_t i = 0; i < dotio::layer_count; ++i)
                if (application.layers.selected(dotio::Layer(i)))
                    application.layers.toggle(dotio::Layer(i));
            played.camera.pixels_per_unit = dotio::zoom_limits.maximum;
            auto &world = played.world();
            std::size_t slot = 0;
            for (const Vec2 at : open_floor(played, view))
                dotio::testing::wake(world, slot++, dotio::from_world(at));
            REQUIRE(slot >= 4);
            if (follows == Follows::enemy) {
                application.select_enemy_in(0);
                application.camera_locked = true;
            }
            if (follows == Follows::ghost) {
                world.get_ghost().body.position = world.get_player().body.position;
                application.ghost = true;
            }
            played.input.press(Key::d);
            played.run(6);
            played.run(1, frame_seconds / 2);
            REQUIRE(application.interpolation() < 0.9);
            if (follows != Follows::ghost)
                REQUIRE(kinetra::length(dotio::drawn_camera_shift(application)) * 50 > 1);
            runtime.camera = played.camera;
            dotio::render_world(runtime, application, view);
            runtime.end();
            const auto agrees = [&](Vec2 pixel, Pixel drawn) {
                const auto pointed = dotio::pointed_at(application, played.camera, view, pixel);
                return pointed.enemy &&
                       shows(drawn, world.get_enemies()[*pointed.enemy].state_traits().color);
            };
            std::vector<Color> colors;
            for (auto &enemy : world.get_enemies())
                if (enemy.is_active)
                    colors.push_back(enemy.state_traits().color);
            int bodies = 0, wrong = 0;
            for (int y = 2; y < int(desktop.y) - 2; y += 3)
                for (int x = 2; x < int(desktop.x) - 2; x += 3) {
                    const Vec2 pixel{float(x) + 0.5f, float(y) + 0.5f};
                    const auto drawn = drawn_at(runtime, pixel);
                    if (std::ranges::none_of(colors, [&](Color color) { return shows(drawn, color); }))
                        continue;
                    ++bodies;
                    wrong +=
                        !agrees(pixel, drawn) &&
                        std::ranges::none_of(std::array{Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}, Vec2{0, -1}},
                                             [&](Vec2 step) { return agrees(pixel + step, drawn); });
                }
            CHECK(bodies > 200);
            CHECK_MESSAGE(wrong == 0, wrong, " of ", bodies, " drawn pixels point at something else");
        }
}

TEST_CASE("a Dotio enemy whose foot is just below the window still shows its top at the bottom edge") {
    Runtime runtime("Dotio bottom edge", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        auto &world = played.world();
        auto &enemy = dotio::testing::wake(world, 0, world.get_player().body.position);
        const float radius = dotio::world_length(enemy.body.radius), top = dotio::standing_height(enemy);
        const SceneCamera eye{played.camera, view};
        int peeking = 0;
        for (int x = 20; x < int(desktop.x); x += 60) {
            const Vec2 edge{float(x), desktop.y - 1};
            const auto sight = eye.ray(edge);
            const auto above = sight.at((top - sight.origin.z) / sight.direction.z);
            const Vec2 foot = Vec2{above.x, above.y} + Vec2{0, -radius * 0.7f};
            const Vec2 shown = pixel_at(played.camera, view, foot + Vec2{0, radius * 0.85f}, top);
            REQUIRE(in_window(played.camera, shown));
            REQUIRE(pixel_at(played.camera, view, foot + Vec2{0, radius}).y > desktop.y);
            enemy.body.position = dotio::from_world(foot);
            runtime.camera = played.camera;
            dotio::render_world(runtime, played.application(), view);
            runtime.end();
            CHECK(shows(drawn_at(runtime, shown), dotio::state_color::attack));
            ++peeking;
        }
        CHECK(peeking > 15);
    }
}

TEST_CASE("a Dotio shot with the pointer on the player's own drawn top leaves on that side of the player") {
    Runtime runtime("Dotio aim close by", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        played.application().debug = played.application().invulnerable = true;
        const float height = view.mode == kinetra::ViewMode::flat ? 0 : dotio::solid_height::player;
        for (int turn = 0; turn < 8; ++turn) {
            CAPTURE(turn);
            const auto &body = played.world().get_player().body;
            const Vec2 side = kinetra::rotated(Vec2{1, 0}, 0.2f + float(turn) * 0.7854f);
            const auto velocity = fired_along(
                played,
                pixel_at(played.camera, view,
                         to_world(body.position) + side * (0.7f * dotio::world_length(body.radius)), height));
            REQUIRE(velocity);
            CHECK(std::abs(kinetra::signed_angle(side, kinetra::flip_y(*velocity))) < 0.05f);
        }
    }
}

TEST_CASE("shift and right-click beside every Dotio enemy keep the selection, in every view") {
    Runtime runtime("Dotio selection kept", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        const auto floor = open_floor(played, view);
        REQUIRE(floor.size() >= 3);
        const auto &enemy = dotio::testing::wake(played.world(), 3, dotio::from_world(floor.front()));
        played.application().select_enemy_in(3);
        int beside = 0;
        for (const Vec2 point : floor) {
            if (kinetra::distance(point, floor.front()) < 3)
                continue;
            played.input.press(Key::shift);
            played.click(pixel_at(played.camera, view, point), MouseButton::right);
            played.input.release(Key::shift);
            CHECK(played.application().selected_enemy() == &enemy);
            ++beside;
        }
        CHECK(beside >= 2);
    }
}

TEST_CASE(
    "Dotio's explain mode explains what stands under the pointer, and no floor it covers, in every view") {
    Runtime runtime("Dotio explained floor", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        auto &world = played.world();
        const auto stands_on = [&](Vec2 at, float margin) {
            const Vec2 local = dotio::from_world(at);
            const auto cell = kinetra::grid_cell(local, dotio::Grid::cell_size);
            return world.terrain_cell(cell.row, cell.column) ||
                   kinetra::distance(local, world.get_player().body.position) <
                       world.get_player().body.radius + margin ||
                   std::ranges::any_of(
                       world.get_objects(),
                       [&](const auto &crate) {
                           return kinetra::distance(local, crate.body.position) < crate.body.radius + margin;
                       });
        };
        const SceneCamera eye{played.camera, view};
        std::vector<Vec2> on_body, on_side, on_floor;
        for (float y = 200; y < 560; y += 10)
            for (float x = 350; x < 930; x += 10) {
                const Vec2 seen = eye.ground({x, y}), flat = played.camera.screen_to_world({x, y});
                if (stands_on(seen, -5) && !stands_on(flat, 5))
                    on_body.push_back({x, y});
                const bool covered =
                    kinetra::distance(dotio::pointed_at(world, eye, {x, y}).at, seen) > 0.01f;
                if (!stands_on(seen, 5) && covered)
                    on_side.push_back({x, y});
                if (!stands_on(seen, 5) && stands_on(flat, -5) && !covered)
                    on_floor.push_back({x, y});
            }
        REQUIRE(on_body.size() >= 4);
        REQUIRE(on_side.size() >= 4);
        REQUIRE(on_floor.size() >= 4);
        played.application().time().set_paused(true);
        played.run(1);
        const auto bare = played.picture(runtime);
        played.click(kinetra_lab::Guide::help_rect().center());
        REQUIRE(played.session->explaining());
        const auto changed = [&](Vec2 pixel) {
            played.input.move_to(pixel);
            played.run(90);
            const auto now = played.picture(runtime);
            int different = 0;
            for (std::size_t i = 0; i < now.size(); i += 4)
                different += !std::equal(now.begin() + std::ptrdiff_t(i), now.begin() + std::ptrdiff_t(i) + 3,
                                         bare.begin() + std::ptrdiff_t(i));
            return different;
        };
        for (std::size_t i = 0; i < 4; ++i) {
            const int with_card = changed(on_body[i * (on_body.size() - 1) / 3]);
            const int with_side_card = changed(on_side[i * (on_side.size() - 1) / 3]);
            const int without = changed(on_floor[i * (on_floor.size() - 1) / 3]);
            CAPTURE(with_card);
            CAPTURE(with_side_card);
            CAPTURE(without);
            CHECK(with_card > without + 4000);
            CHECK(with_side_card > without + 4000);
        }
    }
}

TEST_CASE("a finger drags a Dotio replay by the floor point it holds, after a zoom too, in every view") {
    Runtime runtime("Dotio replay finger", int(phone.x), int(phone.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(phone, view);
        played.fight(120);
        played.die();
        played.open_studio();
        played.input.tap(Key::space);
        played.run(2);
        for (const float notches : {0.f, 2.f}) {
            CAPTURE(notches);
            played.input.move_to({195, 300}).scroll(notches);
            played.run(2);
            Vec2 at{120, 420};
            played.input.touch_down(1, at);
            played.run(1);
            played.input.touch_move(1, at += {60, 0});
            played.run(1);
            const Vec2 held = SceneCamera{played.camera, view}.ground(at);
            const Vec2 stood = played.camera.position;
            for (const Vec2 step : {Vec2{30, -80}, Vec2{-70, -40}, Vec2{20, 90}}) {
                played.input.touch_move(1, at += step);
                played.run(1);
                CHECK(kinetra::distance(SceneCamera{played.camera, view}.ground(at), held) < 0.02f);
            }
            CHECK(kinetra::distance(played.camera.position, stood) > 0.5f);
            played.input.touch_up(1);
            played.run(2);
        }
    }
}

TEST_CASE("Dotio's killcam shows the player at its place in the frame in every view") {
    Runtime runtime("Dotio killcam player", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    Played played(desktop);
    played.clear_enemies();
    const ui::Rect frame_rect{{300, 200}, {640, 360}};
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        runtime.camera = played.camera;
        runtime.begin({});
        const kinetra::Input none = SyntheticInput{}.next_frame();
        ui::FrameState state;
        const auto theme = dotio::theme();
        ui::Frame frame(none, theme, 1, state, &runtime);
        dotio::draw_killcam(frame, frame_rect, played.application(), played.camera, 0.5, view);
        runtime.end();
        const auto camera = dotio::killcam_camera(played.application(), frame_rect, played.camera);
        const auto &body = played.world().get_player().body;
        const float radius = dotio::world_length(body.radius);
        const float height = view.mode == kinetra::ViewMode::flat ? 0 : dotio::solid_height::player;
        for (const Vec2 side : {Vec2{}, Vec2{0.8f, 0}, Vec2{-0.8f, 0}, Vec2{0, 0.8f}, Vec2{0, -0.8f}})
            CHECK(shows(drawn_at(runtime,
                                 frame_rect.corner +
                                     pixel_at(camera, view, to_world(body.position) + side * radius, height)),
                        dotio::player_color));
    }
}

TEST_CASE("Dotio's paths, trails, sensed cells and encounter lines lie on the floor in every view") {
    Runtime runtime("Dotio marks on the floor", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    Played played(desktop);
    auto &application = played.application();
    auto &world = played.world();
    application.debug = application.invulnerable = true;
    dotio::Layers aids;
    aids.toggle(dotio::Layer::aids);
    aids.toggle(dotio::Layer::all_bodies);
    auto trails = aids;
    trails.toggle(dotio::Layer::trail);
    application.layers = trails;
    struct Marks {
        dotio::Layers layers;
        std::vector<Vec2> points;
    };
    const auto marks_of = [&](dotio::Layer layer) {
        Marks marks{aids, {}};
        const auto along = [&](Vec2 from, Vec2 to) {
            for (int part = 1; part < 20; ++part)
                marks.points.push_back(to_world(kinetra::lerp(from, to, float(part) / 20)));
        };
        if (layer == dotio::Layer::paths) {
            marks.layers = {};
            for (const auto each : {dotio::Layer::paths, dotio::Layer::wander_paths,
                                    dotio::Layer::pursue_paths, dotio::Layer::recover_paths})
                marks.layers.toggle(each);
        } else {
            marks.layers.toggle(layer);
        }
        auto &enemies = world.get_enemies();
        const float cell = dotio::Grid::cell_size;
        for (std::size_t slot = 0; slot < enemies.get_size(); ++slot) {
            const auto &enemy = enemies[slot];
            if (!enemy.is_active || enemy.frozen)
                continue;
            if (layer == dotio::Layer::paths && !enemy.is<dotio::Kamikaze>()) {
                const auto route = enemy.route.route();
                for (std::size_t i = 1; i < route.size(); ++i)
                    along(route[i - 1], route[i]);
            } else if (layer == dotio::Layer::sensing) {
                for (const auto &sensed : enemy.sensed_cells()) {
                    const Vec2 center = dotio::Grid::center_of({sensed.row, sensed.column});
                    along(center + Vec2{-cell, -cell} / 2, center + Vec2{cell, -cell} / 2);
                }
            }
        }
        if (layer == dotio::Layer::trail)
            for (std::size_t slot = 0; slot < enemies.get_size(); ++slot)
                if (const auto *trail = application.trail(slot))
                    for (std::size_t i = trail->points().size() / 2; i < trail->points().size(); ++i)
                        marks.points.push_back(to_world(trail->points()[i] - world.world_offset()));
        if (layer == dotio::Layer::encounter)
            for (const auto &plan : world.passing_plans())
                if (plan.movers[0] < enemies.get_size() && plan.movers[1] < enemies.get_size())
                    along(enemies[plan.movers[0]].body.position, enemies[plan.movers[1]].body.position);
        return marks;
    };
    const auto check = [&](dotio::Layer layer) {
        CAPTURE(int(layer));
        const Marks marks = marks_of(layer);
        auto without = layer == dotio::Layer::paths ? dotio::Layers{} : aids;
        const auto kept = application.layers;
        application.time().set_paused(true);
        for (const auto &[name, view] : scene_views) {
            CAPTURE(name);
            const auto drawn = [&](const dotio::Layers &layers) {
                application.layers = layers;
                runtime.camera = played.camera;
                dotio::render_world(runtime, application, view);
                runtime.end();
                return runtime.reader().frame().rgba;
            };
            const auto before = drawn(without), after = drawn(marks.layers);
            const SceneCamera eye{played.camera, view};
            int visible = 0, found = 0;
            for (const Vec2 point : marks.points) {
                const Vec2 local = dotio::from_world(point);
                const auto near = [&](const kinetra::Body &body) {
                    return kinetra::distance(local, body.position) < body.radius + 10;
                };
                bool near_enemy = false;
                for (const auto &enemy : world.get_enemies())
                    near_enemy = near_enemy || (enemy.is_active && near(enemy.body));
                const auto cell = dotio::Grid::cell_of(local);
                const auto pixel = eye.screen(kinetra::at_height(point, 0));
                const ui::Rect clear{{4, 4}, desktop - Vec2{8, 8}};
                if (!pixel || !clear.contains(*pixel) || world.terrain_cell(cell.row, cell.column) ||
                    near(world.get_player().body) ||
                    std::ranges::any_of(world.get_objects(),
                                        [&](const auto &crate) { return near(crate.body); }) ||
                    near_enemy || kinetra::distance(dotio::pointed_at(world, eye, *pixel).at, point) > 0.05f)
                    continue;
                ++visible;
                found += changed_near(before, after, desktop, *pixel);
            }
            CHECK(visible > 5);
            CHECK_MESSAGE(found * 2 >= visible, found, " of ", visible, " visible marks are drawn");
        }
        application.layers = kept;
        application.time().set_paused(false);
    };
    played.fight(300);
    check(dotio::Layer::paths);
    check(dotio::Layer::trail);
    check(dotio::Layer::sensing);
    played.clear_enemies();
    world.set_passing(true);
    world.enemy_tuning().wander = dotio::WanderMode::path;
    const auto home = dotio::Grid::cell_of(world.get_player().body.position);
    dotio::testing::carve(world.grid(), home.row + 1, home.column - 12, home.row + 5, home.column + 12);
    for (std::size_t slot = 0; slot < 2; ++slot) {
        const int side = slot == 0 ? -10 : 10;
        const Vec2 start = dotio::testing::cell_center(home.row + 3, home.column + side),
                   goal = dotio::testing::cell_center(home.row + 3, home.column - side);
        dotio::testing::wake(world, slot, start).route.follow(dotio::plan_route(world.grid(), start, goal));
    }
    for (int update = 0; update < 1200 && world.passing_plans().empty(); ++update)
        dotio::testing::enemy_update(world);
    REQUIRE(world.passing_plans().size() == 1);
    application.debug = true;
    application.layers = aids;
    application.mark_aided();
    check(dotio::Layer::encounter);
}

TEST_CASE("the state name of a Dotio enemy stands right above its drawn top in every view") {
    Runtime runtime("Dotio state names", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.application().debug = true;
        const SceneCamera eye{played.camera, view};
        const auto drawn = [&](const dotio::Layers &layers) {
            played.application().layers = layers;
            runtime.camera = played.camera;
            dotio::render_world(runtime, played.application(), view);
            runtime.end();
            return runtime.reader().frame().rgba;
        };
        dotio::Layers names;
        names.toggle(dotio::Layer::ai_states);
        const Vec2 player = to_world(played.world().get_player().body.position);
        int named = 0;
        for (const Vec2 beside : {Vec2{-14, 9}, Vec2{12, 8}, Vec2{-11, -7}, Vec2{12, -7}, Vec2{0, 9}}) {
            CAPTURE(beside.x);
            CAPTURE(beside.y);
            played.clear_enemies();
            const auto &enemy = dotio::testing::wake(played.world(), 0, dotio::from_world(player + beside));
            const float height = view.mode == kinetra::ViewMode::flat ? 0 : dotio::standing_height(enemy);
            const Vec2 top = pixel_at(played.camera, view, player + beside, height);
            const float radius = dotio::world_length(enemy.body.radius) *
                                 eye.pixels_per_unit(kinetra::at_height(player + beside, height));
            const auto text = changed_area(drawn({}), drawn(names), desktop);
            REQUIRE(text);
            CHECK(std::abs(text->center().x - top.x) < 3);
            CHECK(text->bottom() < top.y - radius);
            CHECK(text->top() > top.y - radius - 20);
            ++named;
        }
        CHECK(named == 5);
    }
}

TEST_CASE("Dotio's end screen plays the killcam in the lab's view, inside its frame") {
    Runtime runtime("Dotio killcam in a session", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    Played played(desktop);
    played.fight(200);
    played.die();
    const kinetra::Input none = SyntheticInput{}.next_frame();
    ui::FrameState state;
    const auto theme = dotio::theme();
    const ui::Frame frame(none, theme, kinetra::DebugMenu::scale(desktop), state);
    const auto place = dotio::killcam_view(frame, {{}, desktop}, *played.session->end_screen());
    REQUIRE(place);
    std::vector<Picture> shown;
    for (const auto &[name, view] : scene_views) {
        played.memory->view = view;
        shown.push_back(cropped(played.picture(runtime), desktop, *place));
    }
    REQUIRE(shown[0].size() > 10000);
    CHECK((shown[0] != shown[1]));
    CHECK((shown[0] != shown[2]));
    CHECK((shown[1] != shown[2]));
}

TEST_CASE("Dotio's session frames on both maps the floor that its window shows in every view") {
    Runtime runtime("Dotio map in a session", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    Played played(desktop);
    played.fight(60);
    played.application().time().set_paused(true);
    for (const bool large : {false, true})
        for (const auto &[name, view] : scene_views) {
            CAPTURE(large);
            CAPTURE(name);
            auto &application = played.application();
            application.large_map = large;
            played.memory->view = view;
            const auto in_session = played.picture(runtime);
            const auto layout = dotio::map_layout(application, runtime.theme(), desktop, false);
            const auto map = large ? layout.large_map : layout.corner_map;
            REQUIRE(map.size.x > 50);
            const auto drawn = [&](SceneView framed) {
                runtime.camera = played.camera;
                dotio::render_world(runtime, application, view);
                dotio::draw_map(runtime, application, false, {}, dotio::map_style, framed);
                runtime.end();
                return cropped(runtime.reader().frame().rgba, desktop, map);
            };
            const auto session = cropped(in_session, desktop, map);
            const auto away_from = [&](SceneView framed) {
                const auto direct = drawn(framed);
                int different = 0;
                for (std::size_t i = 0; i < session.size(); ++i)
                    different += session[i] != direct[i];
                return different;
            };
            const int expected = away_from(view);
            for (const auto &[other_name, other] : scene_views) {
                CAPTURE(other_name);
                if (other != view)
                    CHECK(away_from(other) > expected + 100);
            }
        }
}

TEST_CASE("a moment's text in Dotio makes room for the player where each view draws it") {
    Runtime runtime("Dotio moment beside the player", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    auto theme = dotio::theme();
    theme.motion = ui::calm_motion;
    runtime.set_theme(theme);
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        auto &application = played.application();
        auto &world = played.world();
        application.time().set_paused(true);
        dotio::Feedback feedback(42);
        feedback.advance(0, world, theme.motion);
        world.add_moment({.kind = dotio::MomentKind::death, .at = world.get_player().body.position});
        feedback.advance(frame_seconds, world, theme.motion);
        world.clear_moments();
        feedback.advance(5, world, theme.motion);
        const float width = kinetra::drawn_text_width(runtime, feedback.text());
        const auto settings = settings_for(application);
        const Vec2 player = to_world(world.get_player().body.position);
        const float radius = dotio::world_length(world.get_player().body.radius);
        int made_room = 0;
        for (float below = 5; below < 40; below += 0.5f) {
            CAPTURE(below);
            Camera2D camera = played.camera;
            camera.position = player - Vec2{0, below};
            if (pixel_at(camera, view, player, dotio::solid_height::player).y < 20)
                break;
            const auto place = [&](SceneView seen) {
                return dotio::moment_text_layout(application, theme, camera, width, false, nullptr, {}, seen);
            };
            const auto over_player = [&](const dotio::MomentTextLayout &text) {
                const Vec2 half = Vec2{width, kinetra::font::cap_height} * text.scale / 2;
                const ui::Rect covered{text.center - half, half * 2};
                for (const float height : {0.f, dotio::solid_height::player})
                    for (int turn = 0; turn < 16; ++turn)
                        if (covered.contains(pixel_at(
                                camera, view,
                                player + kinetra::rotated(Vec2{radius, 0}, float(turn) * 0.3927f), height)))
                            return true;
                return false;
            };
            const auto text = place(view), flat = place({});
            CHECK_FALSE(over_player(text));
            if (!over_player(flat) || std::abs(text.center.y - flat.center.y) < 4)
                continue;
            const auto drawn = [&](const dotio::Feedback *shown) {
                runtime.camera = camera;
                dotio::render(runtime, application, settings, kinetra::DebugMenu{}, nullptr, {}, nullptr, {},
                              shown, view);
                return runtime.reader().frame().rgba;
            };
            const auto area = changed_area(drawn(nullptr), drawn(&feedback), desktop);
            REQUIRE(area);
            CHECK(std::abs(area->center().y - text.center.y) < 3);
            ++made_room;
        }
        CHECK(made_room >= 1);
    }
}

TEST_CASE("Dotio's explain mode knows every wall on the floor of the window, to its edges, in every view") {
    Runtime runtime("Dotio explained walls", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        played.run(1);
        const SceneCamera eye{played.camera, view};
        int walls = 0, unknown = 0;
        for (float y = 2; y < desktop.y; y += 9)
            for (float x = 2; x < desktop.x; x += 9) {
                const Vec2 local = dotio::from_world(eye.ground({x, y}));
                const auto cell = dotio::Grid::cell_of(local);
                const Vec2 off = local - dotio::Grid::center_of(cell);
                if (!played.world().terrain_cell(cell.row, cell.column) || std::abs(off.x) > 45 ||
                    std::abs(off.y) > 45)
                    continue;
                const auto *hit = ui::explained_at(played.session->explained(), {x, y}, eye);
                if (hit && !hit->world)
                    continue;
                ++walls;
                unknown += !hit || hit->card != "dotio.object.wall";
            }
        CHECK(walls > 1000);
        CHECK_MESSAGE(unknown == 0, unknown, " of ", walls, " wall pixels have no card");
    }
}

TEST_CASE("Dotio's rings of a moment lie at the tops of the bodies around their place in every view") {
    Runtime runtime("Dotio rings", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const bool calm : {false, true})
        for (const auto &[name, view] : scene_views) {
            CAPTURE(calm);
            CAPTURE(name);
            auto theme = dotio::theme();
            theme.motion = calm ? ui::calm_motion : theme.motion;
            theme.motion.shake_scale = 0;
            theme.motion.flashes = true;
            runtime.set_theme(theme);
            Played played(desktop, view);
            played.clear_enemies();
            auto &application = played.application();
            auto &world = played.world();
            application.time().set_paused(true);
            const auto settings = settings_for(application);
            const SceneCamera eye{played.camera, view};
            const auto drawn = [&](const dotio::Feedback *shown) {
                runtime.camera = played.camera;
                dotio::render(runtime, application, settings, kinetra::DebugMenu{}, nullptr, {}, nullptr, {},
                              shown, view);
                return runtime.reader().frame().rgba;
            };
            const auto check_ring = [&](const dotio::Feedback &feedback, Vec2 at, float top) {
                const auto ring = changed_area(drawn(nullptr), drawn(&feedback), desktop);
                REQUIRE(ring);
                const float across = ring->size.x / eye.pixels_per_unit(kinetra::at_height(at, top)) / 2;
                CHECK(across > 0.5f);
                const auto wanted =
                    kinetra::screen_bounds(eye, kinetra::Aabb{at, at}.expanded({across, across}), top, 0);
                REQUIRE(wanted);
                CHECK(std::abs(ring->center().x - wanted->center().x) < 4);
                CHECK(std::abs(ring->center().y - wanted->center().y) < 4);
                CHECK(std::abs(ring->size.y - wanted->size.y) < 5);
            };
            const Vec2 player = world.get_player().body.position;
            for (const Vec2 beside : {Vec2{-300, -200}, Vec2{280, 180}}) {
                CAPTURE(beside.x);
                dotio::Feedback feedback(42);
                feedback.advance(0, world, theme.motion);
                world.add_moment({.kind = dotio::MomentKind::enemy_hit, .at = player + beside});
                feedback.advance(frame_seconds, world, theme.motion);
                world.clear_moments();
                feedback.advance(0.05, world, theme.motion);
                check_ring(feedback, to_world(player + beside), dotio::solid_height::enemy);
            }
            dotio::Feedback hit(42);
            hit.advance(0, world, theme.motion);
            world.add_moment({.kind = dotio::MomentKind::player_hit, .at = player});
            hit.advance(frame_seconds, world, theme.motion);
            world.clear_moments();
            for (int frame = 0; frame < 60 && hit.flash().intensity(theme.motion) > 0; ++frame)
                hit.advance(0.01, world, theme.motion);
            REQUIRE(hit.shake().highlighted(theme.motion));
            check_ring(hit, to_world(player), dotio::solid_height::player);
        }
}

TEST_CASE("Dotio's player shows its whole top right behind a wall in 2.5D and 3D") {
    Runtime runtime("Dotio player behind a wall", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        auto &world = played.world();
        auto &player = world.get_player().body;
        const auto cell = dotio::Grid::cell_of(player.position);
        const float radius = dotio::world_length(player.radius);
        int behind = 0;
        for (int row = cell.row - 6; row <= cell.row + 6; ++row)
            for (int column = cell.column - 8; column <= cell.column + 8; ++column) {
                if (world.terrain_cell(row, column) || !world.terrain_cell(row + 1, column))
                    continue;
                player.position = dotio::Grid::center_of({row, column}) + Vec2{0, 49.5f - player.radius};
                Camera2D camera = played.camera;
                camera.position = to_world(player.position);
                runtime.camera = camera;
                dotio::render_world(runtime, played.application(), view);
                runtime.end();
                CAPTURE(row);
                CAPTURE(column);
                for (const Vec2 side : {Vec2{}, Vec2{0.8f, 0}, Vec2{-0.8f, 0}, Vec2{0, 0.8f}, Vec2{0, -0.8f}})
                    CHECK(shows(drawn_at(runtime, pixel_at(camera, view, camera.position + side * radius,
                                                           dotio::solid_height::player)),
                                dotio::player_color));
                ++behind;
            }
        CHECK(behind >= 5);
    }
}

TEST_CASE("shift and right-click beside every Dotio enemy take no other enemy that stands closer") {
    Runtime runtime("Dotio selection among two", int(desktop.x), int(desktop.y));
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        played.clear_enemies();
        const auto floor = open_floor(played, view);
        REQUIRE(floor.size() >= 3);
        const auto &selected = dotio::testing::wake(played.world(), 3, dotio::from_world(floor.front()));
        dotio::testing::wake(played.world(), 5, dotio::from_world(floor.back()));
        REQUIRE(kinetra::distance(floor.front(), floor.back()) > 5);
        played.application().select_enemy_in(3);
        int closer_to_the_other = 0;
        for (const Vec2 point : floor) {
            const float from_selected = kinetra::distance(point, floor.front()),
                        from_other = kinetra::distance(point, floor.back());
            if (std::min(from_selected, from_other) < 2.5f)
                continue;
            played.input.press(Key::shift);
            played.click(pixel_at(played.camera, view, point), MouseButton::right);
            played.input.release(Key::shift);
            CHECK(played.application().selected_enemy() == &selected);
            closer_to_the_other += from_other < from_selected;
        }
        CHECK(closer_to_the_other >= 1);
    }
}

TEST_CASE(
    "a Dotio enemy that appears grows in within half a second in 2.5D and 3D, in 2D it stands at once") {
    Runtime runtime("Dotio arrival", int(desktop.x), int(desktop.y));
    runtime.reader().read_back(true);
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Played played(desktop, view);
        auto &application = played.application();
        auto &world = played.world();
        application.debug = application.invulnerable = true;
        application.layers = {};
        const auto arrived = [&]() -> std::optional<std::size_t> {
            for (std::size_t slot = 0; slot < world.get_enemies().get_size(); ++slot)
                if (const auto passed = application.seconds_since_arrival(slot);
                    passed && *passed < frame_seconds * 1.5)
                    return slot;
            return std::nullopt;
        };
        std::optional<std::size_t> slot;
        for (int frame = 0; frame < 60 * 60 && !slot; ++frame) {
            played.run(1);
            slot = arrived();
        }
        REQUIRE(slot);
        const auto generation = world.get_enemies()[*slot].generation();
        const Vec2 beside = Vec2{5, 0};
        const auto shown_width = [&] {
            auto &enemy = world.get_enemies()[*slot];
            REQUIRE(enemy.is_active);
            REQUIRE(enemy.generation() == generation);
            const Vec2 kept = enemy.body.position;
            const Vec2 at = played.camera.position + beside;
            enemy.body.position = dotio::from_world(at);
            const auto drawn = [&](bool shown) {
                enemy.is_active = shown;
                runtime.camera = played.camera;
                dotio::render_world(runtime, application, view);
                runtime.end();
                return runtime.reader().frame().rgba;
            };
            const auto without = drawn(false), with = drawn(true);
            enemy.body.position = kept;
            const auto area = changed_area(without, with, desktop);
            return area ? area->size.x : 0.f;
        };
        const float first = shown_width();
        played.run(8);
        const float later = shown_width();
        played.run(22);
        const float grown = shown_width();
        const float whole =
            2 * dotio::world_length(world.get_enemies()[*slot].body.radius) * played.camera.pixels_per_unit;
        CHECK(std::abs(grown - whole) < 4);
        if (view.mode == kinetra::ViewMode::flat) {
            CHECK(first == grown);
            CHECK(later == grown);
        } else {
            CHECK(first < 0.35f * grown);
            CHECK(later > 1.5f * first);
            CHECK(later < grown);
        }
    }
}
