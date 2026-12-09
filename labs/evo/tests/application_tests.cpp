#include "evo/application.h"

#include "kinetra_lab/debug.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <random>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
std::vector<evo::Founder> wanderers() {
    std::mt19937 random(2);
    return {{evo::Brain::random(random, 0.6f), 0}};
}

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}
} // namespace

TEST_CASE("the first frame fits the whole meadow in the window, above the statistics") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    const auto half = application.world().settings().half_extents;
    const auto low = camera.world_to_screen({-half.x, -half.y}),
               high = camera.world_to_screen({half.x, half.y});
    CHECK(low.x >= 0);
    CHECK(high.x <= 1280);
    CHECK(high.y >= 0);
    // Screen Y grows downward: the meadow's lower edge leaves the footer free.
    CHECK(low.y <= 800 - 70);
    CHECK(camera.pixels_per_unit == application.fit_zoom(camera.viewport));
}

TEST_CASE("a frame runs the ticks its time makes due at the UPS, and none while paused") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.advance(0.5, {}, camera);
    CHECK(application.ticks_run() == 30);
    CHECK(application.world().ticks() == 30);
    application.ups = 240;
    application.advance(0.25, {}, camera);
    CHECK(application.world().ticks() == 90);
    application.paused = true;
    application.advance(1, {}, camera);
    CHECK(application.ticks_run() == 0);
    application.request_single_tick();
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == 91);
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == 91);
    application.tick_limit = 5;
    application.paused = false;
    application.advance(0, {}, camera);
    application.advance(1, {}, camera);
    CHECK(application.ticks_run() == 5);
    application.ups = 0;
    CHECK_THROWS_AS(application.advance(0.1, {}, camera), std::invalid_argument);
}

TEST_CASE("a click selects the creature under it, and a click on nothing none") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.paused = true;
    application.advance(0, {}, camera);
    CHECK(application.selected() == nullptr);
    const auto &target = application.world().creatures()[5];
    evo::Commands click;
    click.select = target.position + kinetra::Vec2{0.2f, -0.1f};
    application.advance(0, click, camera);
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->id == target.id);
    CHECK(application.camera_locked());
    CHECK(camera.position == target.position);
    click.select = kinetra::Vec2{500, 500};
    application.advance(0, click, camera);
    CHECK(application.selected() == nullptr);
    CHECK_FALSE(application.camera_locked());
}

TEST_CASE("creature names follow the selection and last for the current run") {
    evo::WorldSettings rules;
    rules.founders = 2;
    evo::Application application(1, wanderers(), rules);
    auto camera = window();
    application.paused = true;
    const auto first = application.world().creatures()[0].position;
    const auto second = application.world().creatures()[1].position;
    application.advance(0, {.select = first}, camera);
    REQUIRE(application.selected() != nullptr);
    application.rename_selected("  Nova-7  ");
    CHECK(application.selected_name() == "Nova-7");
    CHECK(application.camera_locked());

    application.advance(0, {.select = second}, camera);
    CHECK(application.selected_name().empty());
    application.rename_selected("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    CHECK(application.selected_name() == "ABCDEFGHIJKLMNOPQRSTUVWX");
    application.rename_selected("");
    CHECK(application.selected_name().empty());
    application.advance(0, {.select = first}, camera);
    CHECK(application.selected_name() == "Nova-7");

    std::stringstream file;
    application.world().store(file);
    evo::Application restored(evo::World::restored(file, rules));
    restored.advance(0, {.select = first}, camera);
    REQUIRE(restored.selected() != nullptr);
    CHECK(restored.selected_name().empty());

    application.restart();
    application.advance(0, {.select = application.world().creatures()[0].position}, camera);
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected_name().empty());
}

TEST_CASE("the camera keeps following a creature until released, and can lock on again") {
    evo::Application application(1, wanderers());
    auto camera = window();
    const auto start = application.world().creatures().front().position;
    application.advance(0, {.select = start}, camera);
    application.advance(0.5, {}, camera);
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->position != start);
    CHECK(camera.position == application.selected()->position);
    const auto id = application.selected()->id;
    const auto followed = camera.position;
    application.advance(0.25, {.pan = {1, 0}}, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK(camera.position.x > followed.x);
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->id == id);
    application.advance(0, {.toggle_camera_lock = true}, camera);
    CHECK(application.camera_locked());
    CHECK(camera.position == application.selected()->position);
}

TEST_CASE("a lock taken from the overview gives the overview back when it ends") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    const auto overview = camera.position;
    const float fit = camera.pixels_per_unit;
    const auto at_overview = [&] { return camera.position == overview && camera.pixels_per_unit == fit; };

    // Released in the brain panel, after zooming in on the creature.
    application.advance(0, {.select = application.world().creatures().front().position}, camera);
    application.advance(0.5, {.zoom_steps = 4}, camera);
    REQUIRE(application.camera_locked());
    REQUIRE_FALSE(at_overview());
    application.advance(0, {.toggle_camera_lock = true}, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK(application.selected() != nullptr);
    CHECK(at_overview());

    // Released by a click on empty ground.
    application.advance(0, {.toggle_camera_lock = true}, camera);
    application.advance(0.5, {}, camera);
    REQUIRE_FALSE(at_overview());
    application.advance(0, {.select = application.world().bounds().max * 2}, camera);
    CHECK(application.selected() == nullptr);
    CHECK(at_overview());

    // A user who panned took the camera: a later lock leaves it where the creature was.
    application.advance(0, {.select = application.world().creatures().front().position}, camera);
    application.advance(0.1, {.pan = {1, 0}}, camera);
    application.advance(0, {.toggle_camera_lock = true}, camera);
    application.advance(0.5, {}, camera);
    const auto followed = camera.position;
    application.advance(0, {.toggle_camera_lock = true}, camera);
    CHECK(camera.position == followed);
    CHECK_FALSE(at_overview());
}

TEST_CASE("in the open world a lock that ends leaves the camera where the creature was") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    evo::Application application(1, wanderers(), settings);
    auto camera = window();
    application.advance(0, {}, camera);
    const auto start = camera.position;
    application.advance(0, {.select = application.world().creatures().front().position}, camera);
    application.advance(0.5, {}, camera);
    const auto followed = camera.position;
    REQUIRE(followed != start);
    application.advance(0, {.toggle_camera_lock = true}, camera);
    CHECK(camera.position == followed);
}

TEST_CASE("panning an open habitat reveals more land even with the simulation paused") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    evo::Application application(1, wanderers(), settings);
    auto camera = window();
    application.paused = true;
    application.advance(0, {}, camera);
    const auto *terrain = application.world().open_terrain();
    REQUIRE(terrain != nullptr);
    const auto seen = terrain->size();
    const auto zoom = camera.pixels_per_unit;
    for (int frame = 0; frame < 24; ++frame)
        application.advance(0.1, {.pan = {1, -1}}, camera);
    CHECK(application.world().ticks() == 0);
    CHECK(terrain->size() > seen);
    CHECK(camera.position.x > application.world().bounds().max.x);
    CHECK(camera.position.y < application.world().bounds().min.y);
    CHECK(camera.pixels_per_unit == zoom);
    CHECK(terrain->at(camera.position) != nullptr);
}

TEST_CASE("a selection ends when its creature dies") {
    evo::WorldSettings settings;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.rescue_below = 0;
    settings.rest_cost = 1;
    evo::Application application(1, wanderers(), settings);
    auto camera = window();
    application.advance(0, {}, camera);
    const auto overview = camera.position;
    evo::Commands click;
    click.select = application.world().creatures()[0].position;
    application.advance(0, click, camera);
    REQUIRE(application.selected() != nullptr);
    // Two units of energy at one a second: gone within three seconds.
    application.advance(3, {}, camera);
    CHECK(application.world().creatures().empty());
    CHECK(application.selected() == nullptr);
    CHECK_FALSE(application.camera_locked());
    // The lock was taken from the overview, so the overview comes back.
    CHECK(camera.position == overview);
}

TEST_CASE("space pauses, pan moves the camera and the wheel zooms within its limits") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    evo::Commands commands;
    commands.toggle_pause = true;
    application.advance(0, commands, camera);
    CHECK(application.paused);
    application.advance(0, commands, camera);
    CHECK(!application.paused);
    const auto before = camera.position;
    evo::Commands pan;
    pan.pan = {1, 0};
    application.advance(0.1, pan, camera);
    CHECK(camera.position.x > before.x);
    CHECK(camera.position.y == before.y);
    const float fit = application.fit_zoom(camera.viewport);
    evo::Commands zoom;
    zoom.zoom_steps = 200;
    application.advance(0, zoom, camera);
    CHECK(camera.pixels_per_unit == 120);
    zoom.zoom_steps = -400;
    application.advance(0, zoom, camera);
    CHECK(camera.pixels_per_unit == doctest::Approx(fit / 2));
}

TEST_CASE("the history takes a sample per simulated second and keeps ten minutes") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    CHECK(application.history().size() == 1);
    CHECK(application.history().front().population == 48);
    application.advance(5, {}, camera);
    CHECK(application.history().size() == 6);
    application.ups = 24000;
    application.advance(2, {}, camera);
    CHECK(application.history().size() == evo::Application::history_limit);
    CHECK(application.history().back().population == application.world().creatures().size());
}

TEST_CASE("restart begins a new meadow with the next seed") {
    evo::Application application(7, wanderers());
    auto camera = window();
    application.advance(2, {}, camera);
    application.advance(2, {}, camera);
    camera.pixels_per_unit = 90;
    application.restart();
    CHECK(application.seed() == 8);
    CHECK(application.world().ticks() == 0);
    CHECK(application.history().size() == 1);
    application.paused = true;
    application.advance(0, {}, camera);
    CHECK(camera.pixels_per_unit == application.fit_zoom(camera.viewport));
}

TEST_CASE("an application of a restored world goes on from its tick, and restarts as that world stood") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    evo::World world(settings, 5, wanderers());
    for (int tick = 0; tick < 300; ++tick)
        world.tick();
    std::stringstream file;
    world.store(file);
    evo::Application application(evo::World::restored(file, settings));
    CHECK(application.seed() == 5);
    CHECK(application.world().ticks() == 300);
    CHECK(application.world().settings().habitat == evo::Habitat::maze);
    CHECK(application.world().creatures().size() == world.creatures().size());
    // The history begins where the world stands.
    REQUIRE(application.history().size() == 1);
    CHECK(application.history().front().population == world.creatures().size());
    auto camera = window();
    application.advance(0, {}, camera);
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == 300 + evo::Application::real_time_ups);
    // A restart is the stored world again, not a new one of its founders.
    application.restart();
    CHECK(application.seed() == 5);
    CHECK(application.world().ticks() == 300);
    std::ostringstream again, before;
    application.world().store(again);
    world.store(before);
    CHECK(again.str() == before.str());
    REQUIRE(application.history().size() == 1);
}

TEST_CASE("the debug menu has the run rows, and its rows act on the application") {
    evo::Application application(1, wanderers());
    auto entries = application.debug_entries();
    const auto rows = kinetra::debug_row_labels(entries);
    for (const auto *label : {"RUNNING", "SINGLE TICK", "UPS", "FPS", "RESTART", "ZOOM"})
        CHECK_NOTHROW(kinetra_lab::debug_row(rows, label));
    entries[kinetra_lab::debug_row(rows, "RUNNING")].action();
    CHECK(application.paused);
    entries[kinetra_lab::debug_row(rows, "UPS")].increase();
    CHECK(application.ups == 120);
    entries[kinetra_lab::debug_row(rows, "RESTART")].action();
    CHECK(application.seed() == 2);
    CHECK(application.status().find("seed 2") != std::string::npos);
    CHECK(application.status().find("paused") != std::string::npos);
    entries[kinetra_lab::debug_row(rows, "LAYERS")].action();
    entries = application.debug_entries();
    const auto layer_rows = kinetra::debug_row_labels(entries);
    for (const auto *label : {"VELOCITY", "SENSES", "GOALS", "TERRAIN"})
        entries[kinetra_lab::debug_row(layer_rows, label)].action();
    CHECK(application.layers.velocity);
    CHECK(application.layers.senses);
    CHECK(application.layers.goals);
    CHECK(application.layers.terrain);
}

TEST_CASE("the hand scatters food where it is asked, also while paused, and the status says so") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.paused = true;
    const auto before = application.world().food().size();
    CHECK(application.status().find("scattered") == std::string::npos);
    evo::Commands hand;
    hand.scatter = kinetra::Vec2{2, 1};
    application.advance(1, hand, camera);
    CHECK(application.world().ticks() == 0);
    CHECK(application.world().food().size() > before);
    CHECK(application.status().find(" scattered " + std::to_string(application.world().tally().scattered)) !=
          std::string::npos);
}

TEST_CASE("a frame remembers where each creature stood when its ticks began, for the trail at speed (#627)") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    CHECK_FALSE(application.trail_start(application.world().creatures().front().id));
    // At sixty times real time a frame of a sixtieth of a second runs a simulated second.
    std::vector<std::pair<std::uint32_t, kinetra::Vec2>> before;
    for (const auto &creature : application.world().creatures())
        before.emplace_back(creature.id, creature.position);
    application.ups = 60 * evo::Application::real_time_ups;
    application.advance(1.0 / 60, {}, camera);
    REQUIRE(application.ticks_run() == 60);
    std::size_t far = 0;
    for (const auto &[id, position] : before) {
        const auto *creature = [&]() -> const evo::Creature * {
            for (const auto &living : application.world().creatures())
                if (living.id == id)
                    return &living;
            return nullptr;
        }();
        if (!creature)
            continue;
        const auto start = application.trail_start(id);
        REQUIRE(start);
        CHECK(*start == position);
        far += kinetra::distance(position, creature->position) >
               2 * application.world().settings().creature_radius;
    }
    // Most went farther in one frame than a body's width: what the window draws as trails.
    CHECK(far > before.size() / 2);
    // A child born in the frame had no place when it began.
    const auto newest = application.world().creatures().back().id;
    if (newest > before.back().first)
        CHECK_FALSE(application.trail_start(newest));
    // A paused frame keeps the trails of the last frame that ran; a restart forgets them.
    application.paused = true;
    application.advance(1.0 / 60, {}, camera);
    CHECK(application.trail_start(before.front().first) == before.front().second);
    application.restart();
    CHECK_FALSE(application.trail_start(before.front().first));
}
