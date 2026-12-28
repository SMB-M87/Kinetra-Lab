#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/hand.h"
#include "evo/open_world.h"
#include "evo/zoom_levels.h"

#include "kinetra_lab/debug.h"
#include "kinetra_lab/testing/menu_ids.h"

#include <kinetra/view/synthetic_input.h>

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using Touches = std::vector<std::pair<evo::HandTool, std::uint64_t>>;

std::vector<evo::Founder> wanderers() {
    std::mt19937 random(2);
    return {{evo::Brain::random(random, 0.6f), 0}};
}

evo::Founder a_hunter() {
    std::mt19937 random(3);
    return {evo::Brain::random(random, 0.6f), 1, evo::Role::hunter};
}

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}
}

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
    application.time().set_paused(true);
    application.advance(1, {}, camera);
    CHECK(application.ticks_run() == 0);
    application.time().request_step();
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == 91);
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == 91);
    application.tick_limit = 5;
    application.time().set_paused(false);
    application.advance(0, {}, camera);
    application.advance(1, {}, camera);
    CHECK(application.ticks_run() == 5);
    application.ups = 0;
    CHECK_THROWS_AS(application.advance(0.1, {}, camera), std::invalid_argument);
}

TEST_CASE("slow motion runs the same ticks in more frames, and a queued tick runs one in a paused meadow") {
    evo::Application full(1, wanderers()), slow(1, wanderers());
    auto full_camera = window(), slow_camera = window();
    full.ups = slow.ups = 64;
    slow.time().cycle_speed();
    slow.time().cycle_speed();
    REQUIRE(slow.time().speed() == 0.25);
    full.advance(0, {}, full_camera);
    slow.advance(0, {}, slow_camera);
    for (int frame = 0; frame < 40; ++frame)
        full.advance(1.0 / 64, {}, full_camera);
    for (int frame = 0; frame < 160; ++frame) {
        slow.advance(1.0 / 64, {}, slow_camera);
        CHECK(slow.ticks_run() == (frame % 4 == 3 ? 1u : 0u));
    }
    REQUIRE(full.world().ticks() == 40);
    CHECK(slow.world().ticks() == 40);
    CHECK(slow.status() == full.status());
    REQUIRE(slow.world().creatures().size() == full.world().creatures().size());
    for (std::size_t i = 0; i < full.world().creatures().size(); ++i) {
        CHECK(slow.world().creatures()[i].position == full.world().creatures()[i].position);
        CHECK(slow.world().creatures()[i].energy == full.world().creatures()[i].energy);
    }
    const auto entries = slow.debug_entries();
    CHECK_MESSAGE(entries[kinetra_lab::debug_row(kinetra::debug_row_labels(entries), "UPS")].value() == "64",
                  "the UPS row stays the base rate");

    slow.time().request_step();
    slow.advance(10, {}, slow_camera);
    CHECK(slow.ticks_run() == 1);
    CHECK(slow.time().paused());
    CHECK(slow.status().find("paused") != std::string::npos);
    slow.time().request_step();
    CHECK_THROWS_AS(slow.advance(-1, {}, slow_camera), std::invalid_argument);
    CHECK(slow.time().step_pending());
}

TEST_CASE("a click selects the creature under it, and a click on nothing none") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.time().set_paused(true);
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
    application.time().set_paused(true);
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
    CHECK(camera.position == application.drawn(*application.selected()).position);
    const auto id = application.selected()->id;
    const auto followed = camera.position;
    application.advance(0.25, {.pan = {1, 0}}, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK(camera.position.x > followed.x);
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->id == id);
    application.advance(0, {.toggle_camera_lock = true}, camera);
    CHECK(application.camera_locked());
    CHECK(camera.position == application.drawn(*application.selected()).position);
}

TEST_CASE("a lock taken from the overview gives the overview back when it ends") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    const auto overview = camera.position;
    const float fit = camera.pixels_per_unit;
    const auto at_overview = [&] { return camera.position == overview && camera.pixels_per_unit == fit; };

    application.advance(0, {.select = application.world().creatures().front().position}, camera);
    application.advance(0.5, {.zoom_steps = 4}, camera);
    REQUIRE(application.camera_locked());
    REQUIRE_FALSE(at_overview());
    application.advance(0, {.toggle_camera_lock = true}, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK(application.selected() != nullptr);
    CHECK(at_overview());

    application.advance(0, {.toggle_camera_lock = true}, camera);
    application.advance(0.5, {}, camera);
    REQUIRE_FALSE(at_overview());
    application.advance(0, {.select = application.world().bounds().max * 2}, camera);
    CHECK(application.selected() == nullptr);
    CHECK(at_overview());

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
    application.time().set_paused(true);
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
    application.advance(3, {}, camera);
    CHECK(application.world().creatures().empty());
    CHECK(application.selected() == nullptr);
    CHECK_FALSE(application.camera_locked());
    CHECK(camera.position == overview);
}

TEST_CASE("pan moves the camera and the wheel zooms within its limits") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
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
    CHECK(camera.pixels_per_unit == evo::closest_zoom(application.world().settings(), camera.viewport));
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
    application.time().set_paused(true);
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
    REQUIRE(application.history().size() == 1);
    CHECK(application.history().front().population == world.creatures().size());
    auto camera = window();
    application.advance(0, {}, camera);
    application.advance(1, {}, camera);
    CHECK(application.world().ticks() == 300 + evo::Application::real_time_ups);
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
    CHECK(application.time().paused());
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
    CHECK_FALSE_MESSAGE(application.layers.senses, "SENSES starts lit (#1202)");
    CHECK_FALSE_MESSAGE(application.layers.goals, "GOALS starts lit (#1202)");
    CHECK(application.layers.terrain);
    for (const auto *label : {"SENSES", "GOALS"})
        entries[kinetra_lab::debug_row(layer_rows, label)].action();
    CHECK(application.layers.senses);
    CHECK(application.layers.goals);
}

TEST_CASE("the hand scatters food where it is asked, also while paused, and the status says so") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.time().set_paused(true);
    const auto before = application.world().food().size();
    CHECK(application.status().find("scattered") == std::string::npos);
    evo::Commands hand;
    hand.hand = kinetra::Vec2{2, 1};
    application.advance(1, hand, camera);
    CHECK(application.world().ticks() == 0);
    CHECK(application.world().food().size() > before);
    CHECK(application.status().find(" scattered " + std::to_string(application.world().tally().scattered)) !=
          std::string::npos);
}

TEST_CASE("the hand's toolbar sits bottom right in its room, a named cell per tool: FOOD, WOOD and STONE in "
          "play, all six in LAB, in two rows where one does not fit (#1201, #1229, #1202)") {
    using evo::HandToolbar;
    const kinetra::Vec2 cell{HandToolbar::cell_width, HandToolbar::cell_height};
    for (const kinetra::Vec2 far : {kinetra::Vec2{1280, 800}, kinetra::Vec2{1280, 430},
                                    kinetra::Vec2{640, 480}, kinetra::Vec2{378, 480}}) {
        CAPTURE(far.x);
        for (const bool lab : {false, true}) {
            CAPTURE(lab);
            const auto toolbar = evo::hand_toolbar({4, 28}, far, lab);
            const auto bounds = toolbar.bounds();
            CHECK(bounds.max == far - kinetra::Vec2{HandToolbar::margin, HandToolbar::margin});
            CHECK(bounds.min.x >= 4);
            CHECK(bounds.min.y >= 28);
            CHECK(toolbar.tools == evo::shown_tool_count(lab));
            CHECK(toolbar.rows() == (lab && far.x < 500 ? 2 : 1));
            for (std::size_t index = 0; index < toolbar.tools; ++index) {
                const auto button = toolbar.button(index);
                CHECK((button.max - button.min).x == doctest::Approx(cell.x));
                CHECK((button.max - button.min).y == doctest::Approx(cell.y));
                CHECK(button.min.x >= bounds.min.x + HandToolbar::inset);
                CHECK(button.min.y >= bounds.min.y + HandToolbar::inset);
                CHECK(button.max.x <= bounds.max.x - HandToolbar::inset);
                CHECK(button.max.y <= bounds.max.y - HandToolbar::inset);
                for (std::size_t other = 0; other < index; ++other)
                    CHECK_FALSE(button.overlaps(toolbar.button(other)));
            }
            const auto first = toolbar.button(0), last = toolbar.button(2);
            CHECK(first.min.y == last.min.y);
            CHECK(first.max.y == doctest::Approx(bounds.max.y - HandToolbar::inset));
            CHECK(first.min.x < last.min.x);
        }
    }
    const auto cramped = evo::hand_toolbar({4, 28}, {200, 60}, false);
    CHECK(cramped.corner == kinetra::Vec2{4, 28});
    CHECK(evo::hand_tools == std::array{evo::HandTool::food, evo::HandTool::wood, evo::HandTool::stone,
                                        evo::HandTool::fire, evo::HandTool::drought, evo::HandTool::hunters});
    CHECK(evo::shown_tool_count(false) == 3);
    CHECK(evo::shown_tool_count(true) == 6);
    CHECK(evo::play_tool(evo::HandTool::wood));
    CHECK_FALSE(evo::play_tool(evo::HandTool::fire));
    CHECK(evo::hand_tool_label(evo::HandTool::food) == "FOOD");
    CHECK(evo::hand_tool_label(evo::HandTool::wood) == "WOOD");
    CHECK(evo::hand_tool_label(evo::HandTool::fire) == "FIRE");
    CHECK(evo::hand_tool_label(evo::HandTool::stone) == "STONE");
    CHECK(evo::hand_tool_label(evo::HandTool::drought) == "DROUGHT");
    CHECK(evo::hand_tool_label(evo::HandTool::hunters) == "HUNTERS");
    CHECK(evo::tool_keys[1] == kinetra::Key::two);
    CHECK(evo::tool_keys[2] == kinetra::Key::three);
    CHECK(evo::tool_keys[5] == kinetra::Key::six);
}

constexpr evo::HandToolFlags all{true, true, true, true, true, true},
    no_camps{true, false, false, false, true, false}, with_hunters{true, false, false, false, true, true},
    play{true, true, true, false, false, false};

TEST_CASE(
    "six tools share one row down to the last pixel that holds them, below which 4, 5 and 6 lie in a row "
    "above 1, 2 and 3, column by column (#1229)") {
    using evo::HandToolbar;
    const kinetra::Vec2 near{100, 28};
    constexpr float row_of_six = 6 * 84 + 5 * 6 + 2 * 8;
    const auto wide = evo::hand_toolbar(near, {near.x + row_of_six + HandToolbar::margin, 800}, true);
    CHECK(wide.rows() == 1);
    CHECK(wide.bounds().min.x == doctest::Approx(near.x));
    CHECK(wide.bounds().max.y - wide.bounds().min.y == doctest::Approx(54 + 2 * 8));
    for (std::size_t index = 1; index < wide.tools; ++index) {
        CHECK(wide.button(index).min.x == doctest::Approx(wide.button(index - 1).max.x + 6));
        CHECK(wide.button(index).min.y == wide.button(0).min.y);
    }
    const kinetra::Vec2 far{near.x + row_of_six + HandToolbar::margin - 1, 800};
    const auto narrow = evo::hand_toolbar(near, far, true), in_play = evo::hand_toolbar(near, far, false);
    CHECK(narrow.rows() == 2);
    CHECK(narrow.bounds().max == far - kinetra::Vec2{HandToolbar::margin, HandToolbar::margin});
    CHECK(narrow.bounds().max.y - narrow.bounds().min.y == doctest::Approx(2 * 54 + 6 + 2 * 8));
    for (std::size_t index = 0; index < evo::play_tool_count; ++index) {
        CAPTURE(index);
        const auto lower = narrow.button(index), upper = narrow.button(index + evo::play_tool_count);
        CHECK(upper.min.x == lower.min.x);
        CHECK(upper.max.y == doctest::Approx(lower.min.y - 6));
        CHECK_MESSAGE(lower.min == in_play.button(index).min, "LAB moves no play tool");
        CHECK(evo::picked_tool({}, upper.center(), all, narrow) ==
              evo::hand_tools[index + evo::play_tool_count]);
        CHECK_FALSE(evo::picked_tool({}, upper.center(), all, in_play));
        CHECK_FALSE(in_play.over(upper.center()));
    }
}

TEST_CASE("a tool button's start or a tap on the toolbar picks a tool, as the keys and a click do") {
    const auto toolbar = evo::hand_toolbar({4, 28}, {1280, 800}, true);
    const auto center = [&](std::size_t index) {
        const auto button = toolbar.button(index);
        return (button.min + button.max) / 2;
    };
    const kinetra::Vec2 away{400, 300};
    CHECK_FALSE(evo::picked_tool({false, false}, std::nullopt, all, toolbar));
    CHECK(evo::picked_tool({true, false}, std::nullopt, all, toolbar) == evo::HandTool::food);
    CHECK(evo::picked_tool({false, true}, std::nullopt, all, toolbar) == evo::HandTool::wood);
    CHECK_FALSE(evo::picked_tool({false, true}, std::nullopt, no_camps, toolbar));
    CHECK(evo::picked_tool({false, false}, center(1), all, toolbar) == evo::HandTool::wood);
    CHECK_FALSE(evo::picked_tool({false, false}, away, all, toolbar));
    CHECK(evo::picked_tool({false, false, true}, std::nullopt, all, toolbar) == evo::HandTool::stone);
    CHECK(evo::picked_tool({false, false}, center(2), all, toolbar) == evo::HandTool::stone);
    CHECK_FALSE(evo::picked_tool({false, false, true}, std::nullopt, no_camps, toolbar));
    CHECK_FALSE(evo::picked_tool({false, false}, center(2), no_camps, toolbar));
    CHECK(evo::picked_tool({false, false, false, true}, std::nullopt, all, toolbar) == evo::HandTool::fire);
    CHECK_FALSE(evo::picked_tool({false, false, false, true}, std::nullopt, play, toolbar));
    CHECK_FALSE(evo::picked_tool({false, false}, center(3), play, toolbar));
    CHECK(evo::picked_tool({false, false, false, false, true}, std::nullopt, no_camps, toolbar) ==
          evo::HandTool::drought);
    CHECK(evo::picked_tool({false, false}, center(4), no_camps, toolbar) == evo::HandTool::drought);
    CHECK_FALSE(evo::picked_tool({false, false, false, false, false, true}, std::nullopt, no_camps, toolbar));
    CHECK_FALSE(evo::picked_tool({false, false}, center(5), no_camps, toolbar));
    CHECK(evo::picked_tool({false, false, false, false, false, true}, std::nullopt, with_hunters, toolbar) ==
          evo::HandTool::hunters);
    CHECK(evo::picked_tool({false, false}, center(5), with_hunters, toolbar) == evo::HandTool::hunters);
    kinetra::SyntheticInput input;
    const auto clicked = input.move_to(center(0)).click().next_frame();
    CHECK(evo::picked_tool(clicked, all, toolbar) ==
          evo::picked_tool({false, false}, center(0), all, toolbar));
}

TEST_CASE("a digit key or a click on its button picks a tool, WOOD and STONE only where offered (#628, "
          "#1201)") {
    const auto toolbar = evo::hand_toolbar({4, 28}, {1280, 800}, true),
               play_toolbar = evo::hand_toolbar({4, 28}, {1280, 800}, false);
    kinetra::SyntheticInput input;
    CHECK_FALSE(evo::picked_tool(input.next_frame(), all, toolbar));
    CHECK(evo::picked_tool(input.tap(kinetra::Key::one).next_frame(), all, toolbar) == evo::HandTool::food);
    CHECK(evo::picked_tool(input.tap(kinetra::Key::two).next_frame(), all, toolbar) == evo::HandTool::wood);
    CHECK_FALSE(evo::picked_tool(input.tap(kinetra::Key::two).next_frame(), no_camps, toolbar));
    CHECK(evo::picked_tool(input.tap(kinetra::Key::three).next_frame(), all, toolbar) ==
          evo::HandTool::stone);
    CHECK_FALSE(evo::picked_tool(input.tap(kinetra::Key::three).next_frame(), no_camps, toolbar));
    CHECK(evo::picked_tool(input.tap(kinetra::Key::four).next_frame(), all, toolbar) == evo::HandTool::fire);
    CHECK_FALSE(evo::picked_tool(input.tap(kinetra::Key::four).next_frame(), play, toolbar));
    CHECK(evo::picked_tool(input.tap(kinetra::Key::five).next_frame(), no_camps, toolbar) ==
          evo::HandTool::drought);
    CHECK_FALSE(evo::picked_tool(input.tap(kinetra::Key::six).next_frame(), no_camps, toolbar));
    CHECK(evo::picked_tool(input.tap(kinetra::Key::six).next_frame(), with_hunters, toolbar) ==
          evo::HandTool::hunters);
    CHECK_FALSE(evo::picked_tool(input.tap(kinetra::Key::g).next_frame(), all, toolbar));

    const auto center = [&](std::size_t index) {
        const auto button = toolbar.button(index);
        return (button.min + button.max) / 2;
    };
    CHECK(evo::picked_tool(input.move_to(center(1)).click().next_frame(), all, toolbar) ==
          evo::HandTool::wood);
    CHECK_FALSE(evo::picked_tool(input.move_to(center(1)).click().next_frame(), no_camps, toolbar));
    CHECK(evo::picked_tool(input.move_to(center(0)).click().next_frame(), no_camps, toolbar) ==
          evo::HandTool::food);
    CHECK_FALSE(evo::picked_tool(input.move_to(center(0)).click(kinetra::MouseButton::right).next_frame(),
                                 all, toolbar));
    CHECK_FALSE(evo::picked_tool(input.move_to({400, 300}).click().next_frame(), all, toolbar));
    const auto edge = toolbar.button(1).min + kinetra::Vec2{1, 1};
    CHECK(evo::picked_tool(input.move_to(edge).click().next_frame(), all, toolbar) == evo::HandTool::wood);
    CHECK(toolbar.over(edge));
    CHECK_FALSE(toolbar.over({400, 300}));
    CHECK_FALSE(toolbar.over({200, 12}));
    CHECK_FALSE(play_toolbar.over(center(0)));
    CHECK(play_toolbar.over(center(3)));
    CHECK(evo::picked_tool(input.move_to(center(3)).click().next_frame(), all, play_toolbar) ==
          evo::HandTool::food);
    const auto rim = toolbar.corner + kinetra::Vec2{2, 2};
    CHECK(toolbar.over(rim));
    CHECK_FALSE(evo::picked_tool(input.move_to(rim).click().next_frame(), all, toolbar));
}

TEST_CASE("the hand uses its selected tool: FOOD everywhere, FIRE in LAB only in a settling world (#628, "
          "#1201)") {
    evo::Application meadow(1, wanderers());
    meadow.set_view(evo::View::lab);
    auto camera = window();
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    CHECK(meadow.hand_tool == evo::HandTool::food);
    CHECK_FALSE(meadow.tool_available(evo::HandTool::fire));
    CHECK_FALSE(meadow.tool_available(evo::HandTool::stone));
    CHECK(meadow.available_tools() == no_camps);
    evo::Commands pick_fire;
    pick_fire.pick = evo::HandTool::fire;
    pick_fire.hand = kinetra::Vec2{2, 1};
    meadow.advance(0, pick_fire, camera);
    CHECK(meadow.hand_tool == evo::HandTool::food);
    CHECK(meadow.world().tally().scattered > 0);
    CHECK(meadow.world().tally().hand_fires == 0);
    const auto food = meadow.hand_preview({2, 1});
    CHECK(food.center == kinetra::Vec2{2, 1});
    CHECK(food.radius == meadow.world().settings().hand_radius);
    CHECK(food.ready);
    CHECK(food.hint.empty());
    CHECK(meadow.touched() == Touches{{evo::HandTool::food, meadow.world().tally().scattered}});

    evo::Application settling(evo::stored_open_world());
    settling.set_view(evo::View::lab);
    CHECK(settling.touched().empty());
    settling.advance(0, {}, camera);
    settling.time().set_paused(true);
    REQUIRE(settling.available_tools() == evo::HandToolFlags{true, true, true, true, true, false});
    const auto &world = settling.world();
    const auto cold =
        std::ranges::find_if(world.camps(), [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != world.camps().end());
    const auto center = cold->center;
    const auto scattered = world.tally().scattered;
    settling.advance(0, pick_fire, camera);
    CHECK(settling.hand_tool == evo::HandTool::fire);
    CHECK(settling.fire_feedback() == "FIND A COLD HEARTH");
    CHECK(world.tally().scattered == scattered);

    const auto far = settling.hand_preview({100'000, 100'000});
    CHECK_FALSE(far.ready);
    CHECK(far.hint == "NO COLD HEARTH HERE");
    std::ostringstream before;
    world.store(before);
    const auto aimed = settling.hand_preview(center + kinetra::Vec2{0.5f, 0});
    std::ostringstream after;
    world.store(after);
    CHECK(after.str() == before.str());
    CHECK(aimed.ready);
    CHECK(aimed.center == center);
    CHECK(aimed.radius == world.settings().camp_radius);
    CHECK(aimed.hint == "RIGHT CLICK: LIGHT FIRE");
    CHECK(world.hearth_to_light(center) == &*cold);

    evo::Commands use;
    use.hand = center;
    settling.advance(0, use, camera);
    CHECK(cold->fire);
    CHECK(world.tally().hand_fires == 1);
    CHECK(settling.fire_feedback() == "FIRE LIT");
    CHECK_FALSE(world.hearth_to_light(center));
    CHECK_FALSE(settling.hand_preview(center).ready);

    evo::Commands pick_food;
    pick_food.pick = evo::HandTool::food;
    settling.advance(0, pick_food, camera);
    CHECK(settling.hand_tool == evo::HandTool::food);
    CHECK(settling.fire_feedback().empty());
    settling.advance(0, use, camera);
    CHECK(world.tally().hand_fires == 1);
    CHECK(world.tally().scattered > scattered);
    CHECK(world.ticks() == evo::stored_open_world().ticks());
}

TEST_CASE("the hand starts a drought anywhere, one at a time, and the counter names it (#694)") {
    auto camera = window();
    evo::Application meadow(1, wanderers());
    meadow.set_view(evo::View::lab);
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    REQUIRE(meadow.tool_available(evo::HandTool::drought));
    CHECK(meadow.drought_countdown().empty());
    evo::Commands pick;
    pick.pick = evo::HandTool::drought;
    meadow.advance(0, pick, camera);
    REQUIRE(meadow.hand_tool == evo::HandTool::drought);
    for (const kinetra::Vec2 point : {kinetra::Vec2{0, 0}, kinetra::Vec2{100'000, -100'000}}) {
        const auto preview = meadow.hand_preview(point);
        CHECK(preview.ready);
        CHECK(preview.radius == 0);
        CHECK(preview.hint == "RIGHT CLICK: DROUGHT");
    }

    evo::Commands click;
    click.hand = kinetra::Vec2{100'000, -100'000};
    meadow.advance(0, click, camera);
    const auto &world = meadow.world();
    CHECK(world.tally().droughts == 1);
    CHECK(world.drought_ticks() == 60 * 60);
    CHECK(world.tally().scattered == 0);
    CHECK(meadow.drought_countdown() == "DROUGHT 60 S");
    CHECK(meadow.touched() == Touches{{evo::HandTool::drought, 1}});
    CHECK(meadow.status().find(" droughts 1") != std::string::npos);
    const auto running = meadow.hand_preview({0, 0});
    CHECK_FALSE(running.ready);
    CHECK(running.radius == 0);
    CHECK(running.hint == "A DROUGHT RUNS");

    std::ostringstream before;
    world.store(before);
    meadow.advance(0, click, camera);
    std::ostringstream after;
    world.store(after);
    CHECK(after.str() == before.str());
    CHECK(world.tally().droughts == 1);

    meadow.time().set_paused(false);
    meadow.advance(1.0 / 60, {}, camera);
    REQUIRE(world.drought_ticks() < 60 * 60);
    CHECK(meadow.drought_countdown() == "DROUGHT 60 S");
    while (world.drought_ticks() > 0)
        meadow.advance(1, {}, camera);
    CHECK(meadow.drought_countdown().empty());
    CHECK(meadow.hand_preview({0, 0}).ready);
}

TEST_CASE("the hand releases a pack of hunters from the founder it was given, and the counter names it "
          "(#694)") {
    auto camera = window();
    evo::Application meadow(1, wanderers());
    meadow.set_view(evo::View::lab);
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    CHECK_FALSE(meadow.tool_available(evo::HandTool::hunters));
    CHECK_FALSE(meadow.hunter_founder());
    evo::Commands pick;
    pick.pick = evo::HandTool::hunters;
    meadow.advance(0, pick, camera);
    CHECK(meadow.hand_tool == evo::HandTool::food);
    CHECK_THROWS_AS(meadow.give_hunter_founder(wanderers().front()), std::invalid_argument);

    meadow.give_hunter_founder(a_hunter());
    REQUIRE(meadow.tool_available(evo::HandTool::hunters));
    CHECK(meadow.available_tools() == with_hunters);
    meadow.advance(0, pick, camera);
    REQUIRE(meadow.hand_tool == evo::HandTool::hunters);
    const auto &settings = meadow.world().settings();
    const auto preview = meadow.hand_preview({2, 1});
    CHECK(preview.ready);
    CHECK(preview.center == kinetra::Vec2{2, 1});
    CHECK(preview.radius == settings.hand_radius);
    CHECK(preview.pack == settings.hand_hunters);
    CHECK(preview.hint == "RIGHT CLICK: HUNTERS");
    const auto outside = meadow.hand_preview({100'000, 0});
    CHECK_FALSE(outside.ready);
    CHECK(outside.pack == 0);
    CHECK(outside.hint == "NO ROOM HERE");

    const auto before = meadow.world().creatures().size();
    evo::Commands click;
    click.hand = kinetra::Vec2{2, 1};
    meadow.advance(0, click, camera);
    const auto &world = meadow.world();
    REQUIRE(world.creatures().size() == before + 3);
    CHECK(world.tally().hand_hunters == 3);
    CHECK(world.tally().rescued == 0);
    CHECK(std::ranges::none_of(
        world.founders(), [](const evo::Founder &founder) { return founder.role == evo::Role::hunter; }));
    CHECK(meadow.touched() == Touches{{evo::HandTool::hunters, 3}});
    CHECK(meadow.status().find(" hunters by hand 3") != std::string::npos);

    meadow.restart();
    CHECK(meadow.tool_available(evo::HandTool::hunters));
    CHECK(meadow.world().tally().hand_hunters == 0);
}

TEST_CASE("the play hand offers FOOD and WOOD and STONE while FIRE and DROUGHT and HUNTERS wait in LAB, in "
          "debug mode too, and leaving LAB puts FOOD back in the hand (#1201, #1202)") {
    auto camera = window();
    evo::Application settling(evo::stored_open_world());
    settling.give_hunter_founder(a_hunter());
    settling.advance(0, {}, camera);
    settling.time().set_paused(true);
    CHECK(settling.available_tools() == play);
    for (const auto tool : {evo::HandTool::fire, evo::HandTool::drought, evo::HandTool::hunters}) {
        evo::Commands pick;
        pick.pick = tool;
        settling.advance(0, pick, camera);
        CHECK(settling.hand_tool == evo::HandTool::food);
    }
    settling.debug = true;
    CHECK(settling.available_tools() == play);
    settling.debug = false;
    settling.set_view(evo::View::lab);
    CHECK(settling.available_tools() == all);
    evo::Commands pick;
    pick.pick = evo::HandTool::drought;
    settling.advance(0, pick, camera);
    REQUIRE(settling.hand_tool == evo::HandTool::drought);
    settling.set_view(evo::View::play);
    evo::Commands start;
    start.hand = kinetra::Vec2{0, 0};
    settling.advance(0, start, camera);
    CHECK(settling.hand_tool == evo::HandTool::food);
    CHECK(settling.world().tally().droughts == 0);
}

TEST_CASE("the hand gives a camp five pieces of wood where the preview says ready and WOOD and STONE wait "
          "for a camp (#1201)") {
    constexpr auto wood = static_cast<std::size_t>(evo::Material::wood);
    auto camera = window();
    evo::Application settling(evo::stored_open_world());
    settling.advance(0, {}, camera);
    settling.time().set_paused(true);
    const auto &world = settling.world();
    REQUIRE_FALSE(world.camps().empty());
    const auto &camp = world.camps().front();
    const auto pile = camp.stock[wood];

    evo::Commands pick;
    pick.pick = evo::HandTool::wood;
    settling.advance(0, pick, camera);
    REQUIRE(settling.hand_tool == evo::HandTool::wood);
    const auto far = settling.hand_preview({100'000, 100'000});
    CHECK_FALSE(far.ready);
    CHECK(far.hint == "NO CAMP HERE");
    const auto aimed = settling.hand_preview(camp.center + kinetra::Vec2{0.5f, 0});
    CHECK(aimed.ready);
    CHECK(aimed.center == camp.center);
    CHECK(aimed.radius == world.settings().camp_radius);
    CHECK(aimed.hint == "RIGHT CLICK: GIVE WOOD");

    evo::Commands miss;
    miss.hand = kinetra::Vec2{100'000, 100'000};
    settling.advance(0, miss, camera);
    CHECK(settling.touched().empty());
    CHECK(settling.charges().left(evo::HandTool::wood) == evo::HandCharges::full);

    evo::Commands give;
    give.hand = camp.center;
    settling.advance(0, give, camera);
    CHECK(world.settings().hand_wood == 5);
    CHECK(camp.stock[wood] == pile + 5);
    CHECK(world.tally().hand_wood == 5);
    CHECK(world.tally().scattered == 0);
    CHECK(settling.touched() == Touches{{evo::HandTool::wood, 5}});
    CHECK(settling.status().find(" wood by hand 5") != std::string::npos);
    CHECK(settling.charges().left(evo::HandTool::wood) == evo::HandCharges::full - 1);
    std::ostringstream stored;
    world.store(stored);
    CHECK(stored.str().find("wood 5") != std::string::npos);
    std::istringstream text(stored.str());
    CHECK(evo::World::restored(text, world.settings()).tally().hand_wood == 5);

    auto settings = evo::WorldSettings{};
    settings.settling = true;
    evo::Application early(1, wanderers(), settings);
    early.advance(0, {}, camera);
    early.time().set_paused(true);
    REQUIRE(early.world().camps().empty());
    CHECK_FALSE(early.tool_available(evo::HandTool::wood));
    CHECK_FALSE(early.tool_available(evo::HandTool::stone));
    CHECK(early.tool_available(evo::HandTool::food));
    early.advance(0, pick, camera);
    CHECK(early.hand_tool == evo::HandTool::food);
}

TEST_CASE(
    "each use of a play tool spends one of its three charges: an empty tool does nothing and says "
    "so and a charge refills every ten seconds of the world's time and not while it is paused (#1201)") {
    evo::HandCharges charges;
    CHECK(charges.left(evo::HandTool::food) == 3);
    CHECK(charges.filled(evo::HandTool::food) == 0);
    CHECK(charges.spend(evo::HandTool::food));
    CHECK(charges.spend(evo::HandTool::food));
    CHECK(charges.spend(evo::HandTool::food));
    CHECK_FALSE(charges.spend(evo::HandTool::food));
    CHECK(charges.left(evo::HandTool::food) == 0);
    CHECK(charges.left(evo::HandTool::stone) == 3);
    CHECK(charges.spend(evo::HandTool::drought));
    CHECK(charges.left(evo::HandTool::drought) == 3);
    charges.refill(5);
    CHECK(charges.left(evo::HandTool::food) == 0);
    CHECK(charges.filled(evo::HandTool::food) == doctest::Approx(0.5));
    charges.refill(5);
    CHECK(charges.left(evo::HandTool::food) == 1);
    charges.refill(-1);
    charges.refill(25);
    CHECK(charges.left(evo::HandTool::food) == 3);
    CHECK(charges.filled(evo::HandTool::food) == 0);
    charges.refill(100);
    CHECK(charges.left(evo::HandTool::food) == 3);

    auto camera = window();
    evo::Application meadow(1, wanderers());
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    const auto &tally = meadow.world().tally();
    evo::Commands drop;
    drop.hand = kinetra::Vec2{2, 1};
    std::uint64_t scattered = 0;
    for (int use = 0; use < evo::HandCharges::full; ++use) {
        meadow.advance(0, drop, camera);
        CHECK(tally.scattered > scattered);
        scattered = tally.scattered;
    }
    CHECK(meadow.charges().left(evo::HandTool::food) == 0);
    const auto empty = meadow.hand_preview({2, 1});
    CHECK_FALSE(empty.ready);
    CHECK(empty.hint == "NO CHARGE LEFT: IT REFILLS");
    meadow.advance(0, drop, camera);
    CHECK(tally.scattered == scattered);
    for (int second = 0; second < 20; ++second)
        meadow.advance(1, {}, camera);
    CHECK(meadow.charges().left(evo::HandTool::food) == 0);

    meadow.time().set_paused(false);
    const auto start = meadow.world().ticks();
    while (meadow.world().ticks() - start < std::uint64_t{600})
        meadow.advance(1.0 / 60, {}, camera);
    CHECK(meadow.charges().left(evo::HandTool::food) == 1);
    CHECK(meadow.hand_preview({2, 1}).ready);
    meadow.advance(0, drop, camera);
    CHECK(tally.scattered > scattered);
    CHECK(meadow.charges().left(evo::HandTool::food) == 0);
}

TEST_CASE("a restart starts a fresh run with a full hand, the charge being filled forgotten (#1201)") {
    auto camera = window();
    evo::Application meadow(1, wanderers());
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    evo::Commands drop;
    drop.hand = kinetra::Vec2{2, 1};
    for (int use = 0; use < evo::HandCharges::full; ++use)
        meadow.advance(0, drop, camera);
    REQUIRE(meadow.charges().left(evo::HandTool::food) == 0);
    meadow.time().set_paused(false);
    meadow.advance(1, {}, camera);
    REQUIRE(meadow.charges().filled(evo::HandTool::food) > 0);

    meadow.restart();
    CHECK(meadow.charges().left(evo::HandTool::food) == evo::HandCharges::full);
    CHECK(meadow.hand_preview({2, 1}).ready);
    meadow.advance(0, drop, camera);
    CHECK(meadow.charges().left(evo::HandTool::food) == evo::HandCharges::full - 1);
    CHECK(meadow.charges().filled(evo::HandTool::food) == 0);
}

TEST_CASE("WOOD and STONE leave the hand for FOOD once no camp is left to take them, as after a restart "
          "(#1201)") {
    auto camera = window();
    auto settings = evo::testing::bare(1, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.crafts = 1;
    settings.fire_wood = 1000;
    for (const auto tool : {evo::HandTool::wood, evo::HandTool::stone}) {
        CAPTURE(static_cast<int>(tool));
        evo::Application settling(2, {{evo::testing::chaser(), 2}}, settings);
        while (settling.world().camps().empty() && settling.world().seconds() < 60)
            settling.advance(1, {}, camera);
        REQUIRE_FALSE(settling.world().camps().empty());
        settling.time().set_paused(true);
        evo::Commands pick;
        pick.pick = tool;
        settling.advance(0, pick, camera);
        REQUIRE(settling.hand_tool == tool);

        settling.restart();
        REQUIRE(settling.world().camps().empty());
        REQUIRE_FALSE(settling.tool_available(tool));
        settling.advance(0, {}, camera);
        CHECK(settling.hand_tool == evo::HandTool::food);
        CHECK(settling.hand_preview({2, 1}).hint != "NO CAMP HERE");
    }
}

TEST_CASE("charges refill by the world's time: one charge per ten seconds with the rest kept for the next, "
          "each tool apart, and no time banked while a tool is full (#1201)") {
    evo::HandCharges charges;
    charges.refill(9);
    REQUIRE(charges.spend(evo::HandTool::food));
    charges.refill(1);
    CHECK(charges.left(evo::HandTool::food) == 2);
    CHECK(charges.filled(evo::HandTool::food) == doctest::Approx(0.1));
    charges.refill(9);
    CHECK(charges.left(evo::HandTool::food) == 3);
    CHECK(charges.filled(evo::HandTool::food) == 0);

    for (int use = 0; use < evo::HandCharges::full; ++use)
        REQUIRE(charges.spend(evo::HandTool::food));
    REQUIRE(charges.spend(evo::HandTool::wood));
    CHECK(charges.left(evo::HandTool::wood) == 2);
    CHECK(charges.left(evo::HandTool::stone) == 3);
    charges.refill(25);
    CHECK(charges.left(evo::HandTool::food) == 2);
    CHECK(charges.filled(evo::HandTool::food) == doctest::Approx(0.5));
    CHECK(charges.left(evo::HandTool::wood) == 3);
    CHECK(charges.filled(evo::HandTool::wood) == 0);
    REQUIRE(charges.spend(evo::HandTool::food));
    CHECK(charges.left(evo::HandTool::food) == 1);
    CHECK(charges.filled(evo::HandTool::food) == doctest::Approx(0.5));
    charges.refill(5);
    CHECK(charges.left(evo::HandTool::food) == 2);
    charges.refill(std::numeric_limits<float>::quiet_NaN());
    CHECK(charges.left(evo::HandTool::food) == 2);
    CHECK(charges.filled(evo::HandTool::food) == 0);
    REQUIRE(charges.spend(evo::HandTool::wood));
    CHECK(charges.filled(evo::HandTool::wood) == 0);
    charges.refill(9);
    CHECK(charges.left(evo::HandTool::wood) == 2);
}

TEST_CASE("a charge refills in ten seconds of the world's time whatever the speed, and a step while paused "
          "refills by one tick (#1201)") {
    auto camera = window();
    evo::Application meadow(1, wanderers());
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    evo::Commands drop;
    drop.hand = kinetra::Vec2{2, 1};
    meadow.advance(0, drop, camera);
    REQUIRE(meadow.charges().left(evo::HandTool::food) == 2);

    meadow.ups = 240;
    meadow.time().set_paused(false);
    meadow.advance(0, {}, camera);
    const auto start = meadow.world().ticks();
    for (int frame = 0; frame < 9; ++frame)
        meadow.advance(0.25, {}, camera);
    REQUIRE(meadow.world().ticks() - start == 540);
    CHECK(meadow.charges().left(evo::HandTool::food) == 2);
    CHECK(meadow.charges().filled(evo::HandTool::food) == doctest::Approx(0.9));
    meadow.advance(0.25, {}, camera);
    REQUIRE(meadow.world().ticks() - start == 600);
    CHECK(meadow.charges().left(evo::HandTool::food) == 3);

    meadow.time().set_paused(true);
    meadow.advance(0, drop, camera);
    REQUIRE(meadow.charges().left(evo::HandTool::food) == 2);
    meadow.time().request_step();
    meadow.advance(1, {}, camera);
    REQUIRE(meadow.world().ticks() - start == 601);
    CHECK(meadow.charges().filled(evo::HandTool::food) ==
          doctest::Approx(meadow.world().settings().tick_seconds / evo::HandCharges::refill_seconds));
}

TEST_CASE("WOOD spends its own charges and not those of FOOD or STONE, and an empty WOOD gives no wood and "
          "says so (#1201)") {
    constexpr auto wood = static_cast<std::size_t>(evo::Material::wood);
    auto camera = window();
    evo::Application settling(evo::stored_open_world());
    settling.advance(0, {}, camera);
    settling.time().set_paused(true);
    const auto &world = settling.world();
    REQUIRE_FALSE(world.camps().empty());
    const auto &camp = world.camps().front();
    const auto pile = camp.stock[wood];
    evo::Commands pick;
    pick.pick = evo::HandTool::wood;
    settling.advance(0, pick, camera);
    REQUIRE(settling.hand_tool == evo::HandTool::wood);
    evo::Commands give;
    give.hand = camp.center;
    for (int use = 0; use < evo::HandCharges::full + 1; ++use)
        settling.advance(0, give, camera);
    CHECK(camp.stock[wood] == pile + evo::HandCharges::full * world.settings().hand_wood);
    CHECK(world.tally().hand_wood == 15);
    CHECK(settling.charges().left(evo::HandTool::wood) == 0);
    CHECK(settling.charges().left(evo::HandTool::food) == evo::HandCharges::full);
    CHECK(settling.charges().left(evo::HandTool::stone) == evo::HandCharges::full);
    const auto empty = settling.hand_preview(camp.center);
    CHECK_FALSE(empty.ready);
    CHECK(empty.hint == "NO CHARGE LEFT: IT REFILLS");

    evo::Commands stone;
    stone.pick = evo::HandTool::stone;
    stone.hand = camp.center;
    settling.advance(0, stone, camera);
    CHECK(world.tally().hand_stones == 4);
    CHECK(settling.charges().left(evo::HandTool::stone) == evo::HandCharges::full - 1);
}

TEST_CASE("the hand gives stone where the preview says ready, and the counter names it (#694)") {
    constexpr auto stone = static_cast<std::size_t>(evo::Material::stone);
    auto camera = window();
    evo::Application settling(evo::stored_open_world());
    settling.advance(0, {}, camera);
    settling.time().set_paused(true);
    const auto &world = settling.world();
    REQUIRE_FALSE(world.camps().empty());
    const auto &camp = world.camps().front();
    const auto stones = camp.stock[stone];

    evo::Commands pick;
    pick.pick = evo::HandTool::stone;
    settling.advance(0, pick, camera);
    REQUIRE(settling.hand_tool == evo::HandTool::stone);
    const auto far = settling.hand_preview({100'000, 100'000});
    CHECK_FALSE(far.ready);
    CHECK(far.hint == "NO CAMP HERE");
    CHECK(far.radius == world.settings().hand_radius / 2);
    const auto aimed = settling.hand_preview(camp.center + kinetra::Vec2{0.5f, 0});
    CHECK(aimed.ready);
    CHECK(aimed.center == camp.center);
    CHECK(aimed.radius == world.settings().camp_radius);
    CHECK(aimed.hint == "RIGHT CLICK: GIVE STONE");

    std::ostringstream before;
    world.store(before);
    evo::Commands miss;
    miss.hand = kinetra::Vec2{100'000, 100'000};
    settling.advance(0, miss, camera);
    std::ostringstream after;
    world.store(after);
    CHECK(after.str() == before.str());
    CHECK(settling.touched().empty());

    evo::Commands give;
    give.hand = camp.center;
    settling.advance(0, give, camera);
    CHECK(camp.stock[stone] == stones + world.settings().hand_stones);
    CHECK(world.tally().hand_stones == 4);
    CHECK(world.tally().scattered == 0);
    CHECK(world.tally().touched());
    CHECK(settling.touched() == Touches{{evo::HandTool::stone, 4}});
    CHECK(settling.status().find(" stones by hand 4") != std::string::npos);
    CHECK(world.ticks() == evo::stored_open_world().ticks());

    evo::Application meadow(1, wanderers());
    meadow.advance(0, {}, camera);
    meadow.time().set_paused(true);
    pick.hand = kinetra::Vec2{2, 1};
    meadow.advance(0, pick, camera);
    CHECK(meadow.hand_tool == evo::HandTool::food);
    CHECK(meadow.world().tally().hand_stones == 0);
    CHECK(meadow.world().tally().scattered > 0);
}

TEST_CASE("a frame remembers where each creature stood when its ticks began, for the trail at speed (#627)") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    CHECK_FALSE(application.trail_start(application.world().creatures().front().id));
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
    CHECK(far > before.size() / 2);
    const auto newest = application.world().creatures().back().id;
    if (newest > before.back().first)
        CHECK_FALSE(application.trail_start(newest));
    application.time().set_paused(true);
    application.advance(1.0 / 60, {}, camera);
    CHECK(application.trail_start(before.front().first) == before.front().second);
    application.restart();
    CHECK_FALSE(application.trail_start(before.front().first));
}

namespace {
std::map<std::uint32_t, evo::Pose> poses_of(const evo::World &world) {
    std::map<std::uint32_t, evo::Pose> poses;
    for (const auto &creature : world.creatures())
        poses.emplace(creature.id, evo::Pose{creature.position, creature.facing});
    return poses;
}
}

TEST_CASE("the window draws each creature between its last two ticks, paired by id (#652)") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.ups = 4 * evo::Application::real_time_ups;
    bool born = false, shifted = false;
    for (int frame = 0; frame < 4000 && !(born && shifted); ++frame) {
        auto shadow = application.world();
        const auto start = poses_of(shadow);
        application.advance(4.3 / 240, {}, camera);
        const auto ticks = application.ticks_run();
        REQUIRE(ticks > 0);
        for (std::uint64_t tick = 1; tick < ticks; ++tick)
            shadow.tick();
        const auto before = poses_of(shadow);
        shadow.tick();
        REQUIRE(shadow.creatures().size() == application.world().creatures().size());
        const float share = application.interpolation();
        REQUIRE(share >= 0);
        REQUIRE(share < 1);
        for (const auto &creature : application.world().creatures()) {
            const auto drawn = application.drawn(creature);
            CHECK(kinetra::length(drawn.facing) == doctest::Approx(1).epsilon(1e-5));
            const auto earlier = before.find(creature.id);
            if (earlier == before.end()) {
                CHECK(drawn.position == creature.position);
                CHECK(drawn.facing == creature.facing);
                born = true;
                continue;
            }
            const auto from = earlier->second.position;
            CHECK(kinetra::distance_to_segment(drawn.position, from, creature.position) <= 1e-4f);
            CHECK(kinetra::distance(drawn.position, kinetra::lerp(from, creature.position, share)) <= 1e-4f);
        }
        for (auto id = start.begin(); id != start.end() && std::next(id) != start.end(); ++id)
            if (std::ranges::none_of(application.world().creatures(),
                                     [&](const evo::Creature &creature) { return creature.id == id->first; }))
                shifted = true;
    }
    CHECK(born);
    CHECK(shifted);

    SUBCASE("a frame that runs no tick keeps the earlier poses and moves on along the segment") {
        application.ups = evo::Application::real_time_ups;
        application.advance(1.0 / 60, {}, camera);
        REQUIRE(application.ticks_run() > 0);
        const auto &creature = application.world().creatures().front();
        const auto first = application.drawn(creature).position;
        const float share = application.interpolation();
        application.advance((1 - share) / 2 / 60, {}, camera);
        REQUIRE(application.ticks_run() == 0);
        CHECK(application.interpolation() > share);
        const auto later = application.drawn(creature).position;
        CHECK(kinetra::distance(later, creature.position) <= kinetra::distance(first, creature.position));
        if (kinetra::distance(first, creature.position) > 1e-3f)
            CHECK(kinetra::distance(later, creature.position) < kinetra::distance(first, creature.position));
    }
    SUBCASE("at a share of one, paused, each is drawn exactly where the last tick left it") {
        application.time().set_paused(true);
        application.advance(1.0 / 60, {}, camera);
        CHECK(application.interpolation() == 1);
        for (const auto &creature : application.world().creatures()) {
            CHECK(application.drawn(creature).position == creature.position);
            CHECK(application.drawn(creature).facing == creature.facing);
        }
        application.time().request_step();
        application.advance(0, {}, camera);
        application.time().set_paused(false);
        application.advance(0, {}, camera);
        REQUIRE(application.ticks_run() == 0);
        for (const auto &creature : application.world().creatures())
            CHECK(application.drawn(creature).position == creature.position);
    }
    SUBCASE("a restart forgets the earlier poses") {
        application.restart();
        for (const auto &creature : application.world().creatures())
            CHECK(application.drawn(creature).position == creature.position);
    }
}

TEST_CASE("a gait's phase follows the distance a body travelled, by its size (#652)") {
    const float radius = evo::gait_radius({}, 0.5f);
    CHECK(radius > 0);
    CHECK(evo::gait_radius({.size = 2}, 0.5f) == doctest::Approx(2 * radius));
    CHECK(evo::gait_advance(0.3f, 0, radius) == 0.3f);
    const float slow = evo::gait_advance(0.3f, 0.01f, radius) - 0.3f,
                fast = evo::gait_advance(0.3f, 0.02f, radius) - 0.3f;
    CHECK(slow > 0);
    CHECK(fast == doctest::Approx(2 * slow));
    CHECK(std::abs(evo::gait_advance(3, 100, radius)) <= 3.1416f);
}

TEST_CASE("the window keeps each creature's gait by id while it lives (#652)") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    const auto &world = application.world();
    for (const auto &creature : world.creatures())
        CHECK(application.gait_phase(creature.id) == 0.f);
    application.ups = 4 * evo::Application::real_time_ups;
    std::optional<std::uint32_t> dead;
    for (int frame = 0; frame < 4000 && !dead; ++frame) {
        std::map<std::uint32_t, std::pair<kinetra::Vec2, float>> earlier;
        for (const auto &creature : world.creatures())
            earlier.emplace(creature.id, std::pair{application.drawn(creature).position,
                                                   *application.gait_phase(creature.id)});
        application.advance(4.3 / 240, {}, camera);
        for (const auto &creature : world.creatures()) {
            const auto phase = application.gait_phase(creature.id);
            REQUIRE(phase);
            const auto found = earlier.find(creature.id);
            if (found == earlier.end()) {
                CHECK(*phase == 0);
                continue;
            }
            const float moved = kinetra::distance(found->second.first, application.drawn(creature).position);
            const float turned = kinetra::wrapped_angle(*phase - found->second.second);
            CHECK(turned ==
                  doctest::Approx(kinetra::wrapped_angle(moved / evo::gait_radius(creature.body, 0.5f)))
                      .epsilon(1e-3));
        }
        for (const auto &[id, place] : earlier)
            if (std::ranges::none_of(world.creatures(), [&](const evo::Creature &c) { return c.id == id; }))
                dead = id;
    }
    REQUIRE(dead);
    CHECK_FALSE(application.gait_phase(*dead));
    application.time().set_paused(true);
    application.advance(1.0 / 60, {}, camera);
    const auto &first = world.creatures().front();
    const auto phase = application.gait_phase(first.id);
    application.advance(1.0 / 60, {}, camera);
    CHECK(application.gait_phase(first.id) == phase);
}

TEST_CASE("the living are kept in strictly increasing id order, which drawn() and the gait rely on (#652)") {
    evo::World world(evo::WorldSettings{}, 1, wanderers());
    std::uint64_t births = 0, deaths = 0;
    for (int tick = 0; tick < 200000 && (births == 0 || deaths == 0); ++tick) {
        world.tick();
        deaths += world.deaths().size();
        births = world.tally().births;
        const auto creatures = world.creatures();
        REQUIRE(std::ranges::adjacent_find(creatures,
                                           [](const evo::Creature &earlier, const evo::Creature &later) {
                                               return earlier.id >= later.id;
                                           }) == creatures.end());
    }
    CHECK(births > 0);
    CHECK(deaths > 0);
}

TEST_CASE("a lean is zero going straight, grows with the turn and keeps its sign (#652)") {
    const float push = 12;
    CHECK(evo::lean_of(0, push) == 0);
    CHECK(evo::lean_of(3, push) == doctest::Approx(0.25f));
    CHECK(evo::lean_of(6, push) == doctest::Approx(0.5f));
    CHECK(evo::lean_of(-6, push) == doctest::Approx(-0.5f));
    CHECK(evo::lean_of(100, push) == 1);
    CHECK(evo::lean_of(-100, push) == -1);
    CHECK(evo::swing_of(0, 6) == 0);
    CHECK(evo::swing_of(3, 6) == doctest::Approx(0.5f));
    CHECK(evo::swing_of(-3, 6) == doctest::Approx(-0.5f));
    CHECK(evo::swing_of(60, 6) == 1);
}

TEST_CASE("a body leans by its speed times its angular velocity, a glider by its change of velocity (#652)") {
    evo::WorldSettings settings;
    settings.movement = evo::Movement::body;
    const float push = settings.max_acceleration, rate = settings.turn_rate;
    evo::Creature creature;
    creature.facing = {1, 0};
    creature.velocity = {2, 0};
    CHECK(evo::posed(creature, settings, nullptr, {}).lean == 0);
    CHECK(evo::posed(creature, settings, nullptr, {}).swing == 0);
    creature.angular_velocity = 1;
    const auto left = evo::posed(creature, settings, nullptr, {});
    CHECK(left.lean == doctest::Approx(2 / push));
    CHECK(left.swing == doctest::Approx(1 / rate));
    CHECK(left.position == creature.position);
    CHECK(left.facing == creature.facing);
    creature.velocity = {3, 0};
    CHECK(evo::posed(creature, settings, nullptr, {}).lean > left.lean);
    creature.angular_velocity = 2;
    CHECK(evo::posed(creature, settings, nullptr, {}).swing > left.swing);
    creature.angular_velocity = -1;
    CHECK(evo::posed(creature, settings, nullptr, {}).lean == doctest::Approx(-3 / push));
    CHECK(evo::posed(creature, settings, nullptr, {}).swing == doctest::Approx(-1 / rate));

    settings.movement = evo::Movement::glide;
    creature.angular_velocity = 0;
    const evo::Pose before{{}, {1, 0}};
    creature.velocity = {2, 0};
    CHECK(evo::posed(creature, settings, &before, {2, 0}).lean == 0);
    CHECK(evo::posed(creature, settings, &before, {2, 0}).swing == 0);
    creature.velocity = {2, 0.05f};
    creature.facing = kinetra::normalized(creature.velocity);
    const auto glide = evo::posed(creature, settings, &before, {2, 0});
    CHECK(glide.lean > 0);
    CHECK(glide.swing > 0);
    CHECK(glide.lean == doctest::Approx(kinetra::dot({0, 0.05f}, kinetra::perpendicular(creature.facing)) /
                                        settings.tick_seconds / push));
    creature.velocity = {2, -0.05f};
    creature.facing = kinetra::normalized(creature.velocity);
    CHECK(evo::posed(creature, settings, &before, {2, 0}).lean < 0);
    CHECK(evo::posed(creature, settings, &before, {2, 0}).swing < 0);
    CHECK(evo::posed(creature, settings, nullptr, {}).lean == 0);
}

namespace {
evo::Application turning(evo::Movement movement) {
    auto settings = evo::testing::bare(2, 0);
    settings.movement = movement;
    settings.half_extents = {60, 60};
    settings.decision_ticks = 1;
    settings.breed_energy = settings.energy_limit = 1e9f;
    return evo::Application(3,
                            {{.brain = evo::testing::steady(1, 0.5f), .tribe = 0},
                             {.brain = evo::testing::steady(1, -0.5f), .tribe = 1}},
                            settings);
}
}

TEST_CASE("the window draws each creature leaning into its own turn, paired by id (#652)") {
    for (const auto movement : {evo::Movement::body, evo::Movement::glide}) {
        CAPTURE(evo::movement_name(movement));
        auto application = turning(movement);
        auto camera = window();
        application.ups = evo::Application::real_time_ups;
        for (int frame = 0; frame < 60; ++frame)
            application.advance(1.0 / 60, {}, camera);
        for (const double ticks : {1.4, 2.4}) {
            CAPTURE(ticks);
            application.advance(ticks / 60, {}, camera);
            REQUIRE(application.interpolation() > 0);
            REQUIRE(application.interpolation() < 1);
            const auto &creatures = application.world().creatures();
            REQUIRE(creatures.size() == 2);
            const auto left = application.drawn(creatures[0]), right = application.drawn(creatures[1]);
            CHECK(left.lean > 0.1f);
            CHECK(left.swing > 0.1f);
            CHECK(right.lean < -0.1f);
            CHECK(right.swing < -0.1f);
            const auto now = evo::posed(creatures[0], application.world().settings(), nullptr, {});
            if (movement == evo::Movement::body)
                CHECK(left.lean == doctest::Approx(now.lean).epsilon(0.05));
        }
        application.time().set_paused(true);
        application.advance(1.0 / 60, {}, camera);
        const auto &first = application.world().creatures()[0];
        if (movement == evo::Movement::body)
            CHECK(application.drawn(first).lean ==
                  evo::posed(first, application.world().settings(), nullptr, {}).lean);
        CHECK(application.drawn(first).lean > 0);
    }
}

TEST_CASE("a body going straight is drawn without lean or swing (#652)") {
    auto settings = evo::testing::bare(1, 0);
    settings.movement = evo::Movement::body;
    settings.half_extents = {60, 60};
    settings.decision_ticks = 1;
    settings.breed_energy = settings.energy_limit = 1e9f;
    evo::Application application(3, {{.brain = evo::testing::steady(1, 0), .tribe = 0}}, settings);
    auto camera = window();
    for (int frame = 0; frame < 30; ++frame) {
        application.advance(1.4 / 60, {}, camera);
        const auto drawn = application.drawn(application.world().creatures().front());
        CHECK(drawn.lean == 0);
        CHECK(drawn.swing == 0);
    }
}

TEST_CASE("under flow the application keeps the flows of each whole minute, from a whole minute on (#653)") {
    evo::WorldSettings settings;
    settings.ecology = evo::Ecology::flow;
    evo::World world(settings, 3, wanderers());
    evo::testing::run(world, 30 * 60);
    std::istringstream in(evo::testing::stored(world));
    evo::Application application(evo::World::restored(in, settings));
    auto camera = window();
    application.ups = 60;
    const auto run_to = [&](double seconds) {
        while (application.world().seconds() < seconds - 1e-6)
            application.advance(1.0 / 60, {}, camera);
    };
    const auto at_start = application.world().plants()->ledger();
    run_to(60);
    CHECK_FALSE(application.minute_flows());
    const auto at_minute = application.world().plants()->ledger();
    run_to(120);
    const auto &minute = application.minute_flows();
    REQUIRE(minute);
    CHECK(minute->minute == 2);
    const auto flows = evo::flows_between(at_minute, application.world().plants()->ledger());
    CHECK(minute->flows.light == flows.light);
    CHECK(minute->flows.intake[0] == flows.intake[0]);
    CHECK(minute->flows.light < evo::flows_between(at_start, application.world().plants()->ledger()).light);
    double held = 0;
    for (const auto &creature : application.world().creatures())
        held += creature.energy;
    CHECK(minute->grazers == doctest::Approx(held));
    evo::Application pieces(3, wanderers());
    pieces.ups = 3600;
    for (int frame = 0; frame < 3; ++frame)
        pieces.advance(1, {}, camera);
    CHECK(pieces.world().seconds() >= 60);
    CHECK_FALSE(pieces.minute_flows());
}

TEST_CASE("every row of every section and list of the debug menu has its own valid id (#424)") {
    evo::Application application(1, wanderers());
    const auto found = kinetra_lab::testing::menu_ids([&] { return application.debug_entries(); });
    for (const auto &problem : found.problems)
        FAIL_CHECK(problem);
    CHECK(found.labels.size() > 15);
    CHECK(found.labels.contains("evo.layers.terrain"));
    CHECK(found.labels.contains("evo.systems.grow_food"));
}

TEST_CASE("switching between PLAY and LAB moves nothing: the tick, the camera, the chosen creature, the "
          "hand's charges and the world's fingerprint equal a run that never switches (#1202)") {
    evo::Application switching(3, wanderers()), still(3, wanderers());
    auto camera = window(), other = window();
    switching.advance(0, {}, camera);
    still.advance(0, {}, other);
    const auto id = still.world().creatures().front().id;
    switching.follow(id);
    still.follow(id);
    evo::Commands hand;
    hand.hand = kinetra::Vec2{1, 1};
    switching.advance(0, hand, camera);
    still.advance(0, hand, other);
    for (int frame = 0; frame < 240; ++frame) {
        CAPTURE(frame);
        const auto ticks = switching.world().ticks();
        const auto place = camera.position;
        const auto chosen = switching.selected() ? switching.selected()->id : 0;
        if (frame % 7 == 0)
            switching.set_view(switching.lab() ? evo::View::play : evo::View::lab);
        if (frame % 11 == 0)
            for (const auto layer : evo::see_layers)
                switching.toggle(layer);
        CHECK(switching.world().ticks() == ticks);
        CHECK(camera.position == place);
        CHECK((switching.selected() ? switching.selected()->id : 0) == chosen);
        switching.advance(1.0 / 30, {}, camera);
        still.advance(1.0 / 30, {}, other);
        CHECK(switching.world().fingerprint() == still.world().fingerprint());
        CHECK(camera.position == other.position);
        CHECK(camera.pixels_per_unit == other.pixels_per_unit);
        CHECK(switching.camera_locked() == still.camera_locked());
        CHECK((switching.selected() == nullptr) == (still.selected() == nullptr));
        for (const auto tool : {evo::HandTool::food, evo::HandTool::wood, evo::HandTool::stone}) {
            CHECK(switching.charges().left(tool) == still.charges().left(tool));
            CHECK(switching.charges().filled(tool) == still.charges().filled(tool));
        }
    }
    CHECK(still.world().ticks() > 0);
}

TEST_CASE("LAB opens the panel of the creature already followed, a close lasts until the next tap, and PLAY "
          "opens none (#1202)") {
    evo::Application application(3, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.time().set_paused(true);
    const auto tap = [&](const evo::Creature &creature) {
        evo::Commands commands;
        commands.select = creature.position;
        application.advance(0, commands, camera);
    };
    const auto first = application.world().creatures().front();
    tap(first);
    REQUIRE(application.chosen());
    CHECK(application.panel_creature() == nullptr);
    application.set_view(evo::View::lab);
    REQUIRE(application.panel_creature());
    CHECK(application.panel_creature()->id == application.selected()->id);
    application.close_panel();
    CHECK(application.panel_creature() == nullptr);
    CHECK(application.selected());
    CHECK(application.camera_locked());
    application.set_view(evo::View::lab);
    CHECK(application.panel_creature() == nullptr);
    tap(first);
    CHECK(application.panel_creature());
    application.close_panel();
    application.set_view(evo::View::play);
    CHECK(application.panel_creature() == nullptr);
    application.set_view(evo::View::lab);
    CHECK(application.panel_creature());
    CHECK(application.whole_brain() == nullptr);
    application.debug = true;
    CHECK(application.panel_creature() == nullptr);
    CHECK(application.whole_brain() == application.selected());
}

TEST_CASE("SENSES and GOALS show in LAB and in debug mode, TRAILS, FAMILY and DENSITY in LAB alone (#1202)") {
    evo::Application application(3, wanderers());
    CHECK(evo::see_label(evo::SeeLayer::senses) == "SENSES");
    CHECK(evo::see_label(evo::SeeLayer::density) == "DENSITY");
    for (const auto layer : evo::see_layers) {
        const bool drawn_in_debug = layer == evo::SeeLayer::senses || layer == evo::SeeLayer::goals;
        CAPTURE(evo::see_label(layer));
        application.set_view(evo::View::lab);
        if (!application.sees(layer))
            application.toggle(layer);
        CHECK(application.sees(layer));
        application.set_view(evo::View::play);
        CHECK_FALSE(application.sees(layer));
        application.debug = true;
        CHECK(application.sees(layer) == drawn_in_debug);
        application.debug = false;
        application.set_view(evo::View::lab);
        CHECK(application.sees(layer));
        application.toggle(layer);
        CHECK_FALSE(application.sees(layer));
    }
}

TEST_CASE("GROUND shows in LAB alone, and only in a world whose food follows the ground (#632)") {
    CHECK(evo::see_label(evo::SeeLayer::ground) == "GROUND");
    CHECK(std::ranges::count(evo::see_layers, evo::SeeLayer::ground) == 0);
    for (const auto mode : evo::ground_modes) {
        CAPTURE(evo::ground_mode_name(mode));
        evo::WorldSettings settings;
        settings.ground.mode = mode;
        evo::Application application(3, wanderers(), settings);
        application.set_view(evo::View::lab);
        CHECK_FALSE(application.sees(evo::SeeLayer::ground));
        const auto fingerprint = application.world().fingerprint();
        application.toggle(evo::SeeLayer::ground);
        CHECK(application.sees(evo::SeeLayer::ground) == (mode == evo::GroundMode::on));
        application.set_view(evo::View::play);
        application.debug = true;
        CHECK_FALSE(application.sees(evo::SeeLayer::ground));
        application.set_view(evo::View::lab);
        application.toggle(evo::SeeLayer::ground);
        CHECK_FALSE(application.sees(evo::SeeLayer::ground));
        CHECK(application.world().fingerprint() == fingerprint);
    }
}

TEST_CASE("a strong tool in the hand does nothing once the view is PLAY: the same press scatters food, and "
          "LAB's charges are PLAY's (#1202)") {
    evo::Application application(1, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.time().set_paused(true);
    application.set_view(evo::View::lab);
    evo::Commands pick;
    pick.pick = evo::HandTool::drought;
    application.advance(0, pick, camera);
    REQUIRE(application.hand_tool == evo::HandTool::drought);
    application.set_view(evo::View::play);
    evo::Commands press = pick;
    press.hand = kinetra::Vec2{2, 2};
    application.advance(0, press, camera);
    CHECK(application.world().tally().droughts == 0);
    CHECK(application.world().tally().scattered > 0);
    CHECK(application.hand_tool == evo::HandTool::food);
    CHECK(application.charges().left(evo::HandTool::food) == evo::HandCharges::full - 1);
    application.set_view(evo::View::lab);
    CHECK(application.charges().left(evo::HandTool::food) == evo::HandCharges::full - 1);
    press.pick = evo::HandTool::drought;
    application.advance(0, press, camera);
    CHECK(application.world().tally().droughts == 1);
    CHECK(application.charges().left(evo::HandTool::food) == evo::HandCharges::full - 1);
}

TEST_CASE("a restart in LAB starts the trails anew: no creature has walked before the new world began "
          "(#1202)") {
    evo::Application application(3, wanderers());
    auto camera = window();
    application.set_view(evo::View::lab);
    for (int second = 0; second < 5; ++second)
        application.advance(1, {}, camera);
    REQUIRE(application.walks().of(application.world().creatures().front().id).size() > 1);
    application.restart();
    for (const auto &creature : application.world().creatures()) {
        CAPTURE(creature.id);
        CHECK(application.walks().of(creature.id) == std::vector{creature.position});
    }
}

TEST_CASE("in LAB a tap on empty ground closes the panel and lets the creature go (#1202)") {
    evo::Application application(3, wanderers());
    auto camera = window();
    application.advance(0, {}, camera);
    application.time().set_paused(true);
    application.set_view(evo::View::lab);
    application.follow(application.world().creatures().front().id);
    REQUIRE(application.panel_creature());
    evo::Commands empty;
    empty.select = application.world().bounds().max * 5;
    application.advance(0, empty, camera);
    CHECK(application.panel_creature() == nullptr);
    CHECK(application.selected() == nullptr);
    CHECK(application.lab());
}

TEST_CASE("a refused touch changes nothing, also without a charge left, and FIRE still tells that it "
          "found no cold hearth (#1203)") {
    evo::Application application(evo::stored_open_world());
    application.set_view(evo::View::lab);
    std::vector<std::string> told;
    application.executed = [&](std::string_view line) { told.emplace_back(line); };
    REQUIRE_FALSE(application.world().camps().empty());
    const auto camp = application.world().camps().front().center;
    for (const auto tool : {evo::HandTool::food, evo::HandTool::wood, evo::HandTool::stone}) {
        CAPTURE(evo::hand_tool_label(tool));
        for (int charge = 0; charge < evo::HandCharges::full; ++charge)
            application.touch(tool, camp);
        REQUIRE(application.charges().left(tool) == 0);
        CHECK(told.size() == static_cast<std::size_t>(evo::HandCharges::full));
        told.clear();
        const auto before = application.world().fingerprint();
        application.touch(tool, camp);
        CHECK(application.touch_refusal(tool, camp) == "NO CHARGE LEFT: IT REFILLS");
        CHECK(application.world().fingerprint() == before);
        CHECK(told.empty());
    }
    const auto before = application.world().fingerprint();
    application.touch(evo::HandTool::fire, {100'000, 100'000});
    CHECK(application.fire_feedback() == "FIND A COLD HEARTH");
    CHECK(application.world().fingerprint() == before);
    CHECK(told.empty());
}

namespace {

evo::WorldSettings hunting_ground() {
    auto settings = evo::testing::bare(24, 3);
    settings.half_extents = {24, 16};
    settings.lifespan = 20;
    settings.birth_energy = 1;
    settings.breed_energy = 2;
    settings.population_limit = 40;
    settings.food_at_start = 60;
    settings.food_per_second = 20;
    return settings;
}

evo::Application hunt(const evo::WorldSettings &settings = hunting_ground()) {
    return {3, {{evo::testing::chaser(), 0}, {evo::testing::chaser(), 1, evo::Role::hunter}}, settings};
}

constexpr double frame_seconds = 1.0 / 60;

template <class Done>
void film_until(evo::Application &application, kinetra::Camera2D &camera, double viewer_seconds, Done done) {
    for (double seconds = 0; !done(); seconds += frame_seconds) {
        REQUIRE(seconds < viewer_seconds);
        application.advance(frame_seconds, {}, camera);
    }
}

void film_a_scene(evo::Application &application, kinetra::Camera2D &camera) {
    application.set_documentary(true);
    film_until(application, camera, 60, [&] {
        return application.scene() && application.scene()->seconds > evo::Application::glide_seconds;
    });
}

bool beside(kinetra::Vec2 one, kinetra::Vec2 other) {
    return kinetra::distance(one, other) < 1e-3f;
}

std::string without_squares(const evo::World &world) {
    std::istringstream in(evo::testing::stored(world));
    std::string text, line;
    while (std::getline(in, line))
        if (!line.starts_with("squares ") && !line.starts_with("q "))
            text += line + '\n';
    return text;
}

}

TEST_CASE("the documentary films a story at line zoom, follows its subject and leaves the world as it is, in "
          "PLAY and in LAB (#647)") {
    for (const auto view : {evo::View::play, evo::View::lab}) {
        auto filmed = hunt(), plain = hunt();
        auto camera = window(), other = window();
        filmed.set_view(view);
        plain.set_view(view);
        CHECK_FALSE(filmed.documentary());
        CHECK(filmed.scene() == nullptr);
        filmed.set_documentary(true);
        std::size_t followed = 0, scenes = 0;
        double before = 0;
        for (int frame = 0; frame < 1500; ++frame) {
            filmed.advance(frame_seconds, {}, camera);
            plain.advance(frame_seconds, {}, other);
            const auto *scene = filmed.scene();
            if (!scene)
                continue;
            scenes += scenes == 0 || scene->seconds < before ? 1u : 0u;
            before = scene->seconds;
            if (scene->seconds <= evo::Application::glide_seconds)
                continue;
            CHECK(camera.pixels_per_unit == evo::Application::line_zoom);
            CHECK(camera.position == filmed.scene_place());
            if (const auto *subject = filmed.scene_subject()) {
                CHECK(subject->id == scene->story.subject);
                CHECK(filmed.scene_place() == filmed.drawn(*subject).position);
                ++followed;
            }
        }
        CHECK(scenes > 1);
        CHECK(followed > 60);
        CHECK(filmed.documentary());
        CHECK(evo::testing::stored(filmed.world()) == evo::testing::stored(plain.world()));
    }
}

TEST_CASE("the documentary sees every tick of a frame and counts its scenes in the viewer's seconds, not in "
          "the world's (#647)") {
    for (const std::uint64_t ticks : {1U, 4U}) {
        CAPTURE(ticks);
        auto application = hunt();
        application.ups = 60 * ticks;
        auto camera = window();
        application.set_documentary(true);
        std::size_t scenes = 0, between = 0;
        double before = 0;
        std::uint64_t began = 0;
        for (std::uint64_t frame = 0; frame < 1500; ++frame) {
            application.advance(frame_seconds, {}, camera);
            const auto *scene = application.scene();
            if (!scene)
                continue;
            if (scenes == 0 || scene->seconds < before) {
                if (scenes > 0)
                    CHECK(frame - began >= 359);
                began = frame;
                ++scenes;
                between += scene->story.tick % ticks != 0 ? 1u : 0u;
            }
            before = scene->seconds;
        }
        CHECK(application.world().ticks() >= 1490 * ticks);
        CHECK(scenes > 1);
        CHECK(scenes <= 5);
        CHECK((between > 0) == (ticks > 1));
    }
}

TEST_CASE("a pause stops the time of a scene and its glide, and a single step does not start another "
          "(#647)") {
    auto application = hunt();
    auto camera = window();
    application.set_documentary(true);
    film_until(application, camera, 60,
               [&] { return application.scene() && application.scene()->seconds > 1; });
    const auto shown = *application.scene();
    application.time().set_paused(true);
    application.advance(0, {}, camera);
    const auto still = camera;
    for (int second = 0; second < 30; ++second) {
        application.advance(1, {}, camera);
        CHECK(camera.position == still.position);
        CHECK(camera.pixels_per_unit == still.pixels_per_unit);
    }
    for (int step = 0; step < 30; ++step) {
        application.time().request_step();
        application.advance(1, {}, camera);
    }
    REQUIRE(application.documentary());
    CHECK(application.scene()->story == shown.story);
    CHECK(application.scene()->seconds == shown.seconds);
    application.time().set_paused(false);
    application.advance(frame_seconds, {}, camera);
    CHECK(application.scene()->seconds > shown.seconds);
}

TEST_CASE("the documentary glides to a story in the view or beside it, and cuts to a far one (#647)") {
    std::size_t glides = 0, cuts = 0;
    auto settings = hunting_ground();
    settings.half_extents = {60, 40};
    settings.founders = 120;
    settings.hunters = 20;
    settings.population_limit = 200;
    auto application = hunt(settings);
    auto camera = window();
    application.advance(0, {}, camera);
    application.set_documentary(true);
    double before = 100;
    for (int frame = 0; frame < 2400; ++frame) {
        const auto earlier = camera;
        const bool filming = application.scene() != nullptr;
        application.advance(frame_seconds, {}, camera);
        const auto *scene = application.scene();
        if (!scene)
            continue;
        const bool began = !filming || scene->seconds < before;
        before = scene->seconds;
        if (began && scene->cuts) {
            ++cuts;
            CHECK(camera.position == application.scene_place());
            CHECK(camera.pixels_per_unit == evo::Application::line_zoom);
        } else if (began) {
            ++glides;
            CHECK(beside(camera.position, earlier.position));
            CHECK(camera.pixels_per_unit == doctest::Approx(earlier.pixels_per_unit));
        } else {
            const float moved = kinetra::distance(camera.position, earlier.position);
            CHECK_MESSAGE(moved * camera.pixels_per_unit < 100, "no jump within a scene");
        }
    }
    CHECK(glides > 0);
    CHECK(cuts > 0);
}

TEST_CASE("every input that asks for the camera ends the documentary where the camera is, and then does what "
          "it always does (#647)") {
    auto application = hunt();
    auto camera = window();
    std::vector<std::string> told;
    application.executed = [&](std::string_view line) { told.emplace_back(line); };
    const auto somewhere = application.world().bounds().center();
    struct Input {
        evo::Commands commands;
        bool moves{};
    };
    evo::Commands pan, drag, wheel, select, choose, nobody, hand, pick, lock, next, look;
    pan.pan = {1, 0};
    drag.drag = {40, 0};
    wheel.zoom_steps = 2;
    select.select = somewhere;
    choose.choose = evo::Choice{0};
    nobody.choose = evo::Choice{};
    hand.hand = somewhere;
    pick.pick = evo::HandTool::food;
    lock.toggle_camera_lock = true;
    next.next_cluster = true;
    look.look_at = somewhere;
    for (auto [commands, moves] :
         {Input{pan, true}, Input{drag, true}, Input{wheel}, Input{select}, Input{choose}, Input{nobody},
          Input{hand}, Input{pick}, Input{lock}, Input{next, true}, Input{look, true}}) {
        application.clear_selection();
        film_a_scene(application, camera);
        CHECK(told == std::vector<std::string>{"documentary on"});
        const auto filmed = camera;
        if (commands.choose && commands.choose->creature)
            commands.choose->creature =
                std::ranges::find_if(application.world().creatures(), [&](const evo::Creature &creature) {
                    return creature.id != application.scene()->story.subject;
                })->id;
        application.advance(frame_seconds, commands, camera);
        CHECK_FALSE(application.documentary());
        CHECK(application.scene() == nullptr);
        REQUIRE(told.size() >= 2);
        CHECK(told[1] == "documentary off");
        CHECK((camera.position != filmed.position) == (moves || application.camera_locked()));
        CHECK((camera.pixels_per_unit != filmed.pixels_per_unit) == (commands.zoom_steps != 0));
        if (commands.look_at)
            CHECK(camera.position == somewhere);
        if (commands.hand)
            CHECK(told.back() == evo::hand_command(evo::HandTool::food, somewhere));
        if (commands.choose && commands.choose->creature) {
            REQUIRE(application.selected());
            CHECK(application.camera_locked());
            CHECK(camera.position == application.drawn(*application.selected()).position);
        } else if (!application.camera_locked()) {
            const auto left = camera;
            application.advance(0.5, {}, camera);
            CHECK(camera.position == left.position);
            CHECK(camera.pixels_per_unit == left.pixels_per_unit);
        }
        told.clear();
    }
}

TEST_CASE(
    "a creature followed, a rule changed, the zoom row and a creature sent end the documentary, but the "
    "speed, a pause, the frame rate and the view do not (#647)") {
    auto application = hunt();
    auto camera = window();
    const auto ends = [&](auto act) {
        film_a_scene(application, camera);
        act();
        application.advance(0, {}, camera);
        return !application.documentary();
    };
    CHECK_FALSE(ends([] {}));
    CHECK_FALSE(ends([&] { application.change_rule(evo::LiveRule::speed, 4); }));
    CHECK_FALSE(ends([&] { application.change_rule(evo::LiveRule::speed, 1); }));
    CHECK_FALSE(ends([&] { application.time().cycle_speed(); }));
    CHECK_FALSE(ends([&] { application.time().cycle_speed(); }));
    CHECK_FALSE(ends([&] { application.time().set_paused(true); }));
    application.time().set_paused(false);
    CHECK_FALSE(ends([&] { application.frame_rate_setting.entry().increase(); }));
    CHECK_FALSE(ends([&] { application.set_view(evo::View::lab); }));
    CHECK_FALSE(ends([&] { application.set_view(evo::View::play); }));
    CHECK(ends([&] { application.follow(application.world().creatures().back().id); }));
    REQUIRE(application.camera_locked());
    CHECK(ends([&] { application.change_rule(evo::LiveRule::food, 2); }));
    CHECK_FALSE_MESSAGE(application.camera_locked(), "the lock does not come back");
    CHECK(application.selected());
    CHECK(ends([&] { application.reset_rules(); }));
    CHECK(ends([&] {
        const auto rows = application.debug_entries();
        rows[kinetra_lab::debug_row(kinetra::debug_row_labels(rows), "ZOOM")].increase();
    }));
    CHECK(ends([&] { application.touch(evo::HandTool::food, {0, 0}); }));
    CHECK(ends([&] { application.close_panel(); }));
    application.follow(application.world().creatures().back().id);
    application.set_documentary(true);
    CHECK_FALSE(application.camera_locked());
    application.rename_selected("Ann");
    CHECK_FALSE(application.documentary());
    CHECK(application.selected_name() == "Ann");
    CHECK(ends([&] { application.give_camera_back(); }));
}

TEST_CASE("a scene goes on where its subject died, with what it told, also after the world went on (#647)") {
    auto settings = hunting_ground();
    settings.lifespan = 8;
    auto application = hunt(settings);
    auto camera = window();
    application.advance(0, {}, camera);
    application.set_documentary(true);
    std::size_t died = 0;
    for (int frame = 0; frame < 60 * 60 && died < 2; ++frame) {
        const auto before = application.scene() ? std::optional(*application.scene()) : std::nullopt;
        const bool lived = application.scene_subject() != nullptr;
        const auto place = application.scene_place();
        application.advance(frame_seconds, {}, camera);
        if (!before || !lived || !(application.scene()->story == before->story) ||
            application.scene_subject())
            continue;
        ++died;
        for (int later = 0; later < 60 && application.scene()->story == before->story; ++later) {
            CHECK(application.scene_place() == place);
            CHECK(application.scene_subject() == nullptr);
            CHECK(application.scene()->score == before->score);
            CHECK(application.scene()->subject_name == before->subject_name);
            application.advance(frame_seconds, {}, camera);
        }
    }
    CHECK(died == 2);
}

TEST_CASE("a creature that carries its line's name keeps it in the story of its death (#647)") {
    evo::WorldSettings brief;
    brief.lifespan = 6;
    evo::Application application(evo::stored_open_world(brief));
    auto founder = evo::graduate_founders(evo::stored_schools()).front();
    founder.role = evo::Role::grazer;
    application.send({"Yara", "", founder});
    const auto bearer = application.world().arrivals()[0]->first;
    REQUIRE(application.name_of(bearer) == "Yara");
    auto scout = application.world();
    while (std::ranges::find(scout.creatures(), bearer, &evo::Creature::id) != scout.creatures().end())
        scout.tick();
    auto camera = window();
    while (application.world().ticks() + 1 < scout.ticks())
        application.advance(frame_seconds, {}, camera);
    application.set_documentary(true);
    film_until(application, camera, 1, [&] { return application.world().ticks() == scout.ticks(); });
    CHECK(application.name_of(bearer).empty());
    REQUIRE(application.scene());
    CHECK(application.scene()->story.subject == bearer);
    CHECK(application.scene()->story.kind == evo::StoryKind::old_age);
    CHECK(application.scene()->story.named);
    CHECK(application.scene()->subject_name == "Yara");
}

TEST_CASE("the documentary goes on after a restart, with the new world's stories only (#647)") {
    auto application = hunt();
    auto camera = window();
    film_a_scene(application, camera);
    application.restart();
    CHECK(application.documentary());
    CHECK(application.scene() == nullptr);
    application.advance(0, {}, camera);
    CHECK(camera.pixels_per_unit == application.fit_zoom(camera.viewport));
    film_until(application, camera, 60, [&] { return application.scene() != nullptr; });
    const auto &story = application.scene()->story;
    CHECK(story.first);
    CHECK(story.tick <= application.world().ticks());
    application.play_again();
    CHECK(application.documentary());
    CHECK(application.scene() == nullptr);
}

TEST_CASE("in a window that shows more than the whole world at line zoom, a scene is filmed no farther away "
          "than the whole world (#647)") {
    auto application = hunt();
    auto camera = window();
    camera.viewport = {3840, 2160};
    film_a_scene(application, camera);
    const float whole = application.fit_zoom(camera.viewport);
    REQUIRE(whole > evo::Application::line_zoom);
    CHECK(camera.pixels_per_unit == whole);
    CHECK(camera.position == application.scene_place());
}

TEST_CASE("a creature sent to another world ends the documentary there, before the creature is told of "
          "(#647)") {
    auto application = hunt();
    auto camera = window();
    film_a_scene(application, camera);
    std::vector<std::string> told;
    application.executed = [&](std::string_view line) { told.emplace_back(line); };
    const evo::Newcomer newcomer{"Yara", "", evo::graduate_founders(evo::stored_schools()).front()};
    application.send_to(evo::stored_open_world(), std::nullopt, newcomer);
    CHECK_FALSE(application.documentary());
    CHECK(application.scene() == nullptr);
    CHECK(application.camera_locked());
    CHECK(told == std::vector<std::string>{"documentary off", evo::send_command(newcomer)});
}

TEST_CASE("the documentary lets go of a followed line, keeps its names, and a restart does not take the line "
          "up again (#647)") {
    evo::Application application(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings());
    auto camera = window();
    application.advance(0, {}, camera);
    REQUIRE(application.following_line());
    const auto founder = application.selected()->id;
    application.set_documentary(true);
    CHECK_FALSE(application.following_line());
    CHECK_FALSE(application.camera_locked());
    CHECK_MESSAGE(application.chosen() == nullptr, "nobody chose the creature the line showed");
    film_until(application, camera, 90, [&] {
        return application.scene() && application.scene()->story.kind == evo::StoryKind::birth;
    });
    CHECK(application.scene()->story.first);
    CHECK(application.scene()->story.other == founder);
    CHECK(application.scene()->subject_name == "BO");
    CHECK(application.scene()->other_name == application.line_name());
    application.restart();
    application.advance(0, {}, camera);
    CHECK(application.documentary());
    CHECK_FALSE(application.line_name().empty());
    CHECK_FALSE(application.camera_locked());
    CHECK_FALSE(application.following_line());
    CHECK(camera.pixels_per_unit == evo::Application::line_zoom);
    application.give_camera_back();
    const auto left = camera;
    application.advance(1, {}, camera);
    CHECK(camera.position == left.position);
}

TEST_CASE("a card that stops the world in PLAY stops the scene too, and closing it lets both go on (#647)") {
    evo::WorldSettings brief;
    brief.lifespan = 8;
    auto world = evo::stored_open_world(brief);
    auto founder = evo::graduate_founders(evo::stored_schools()).front();
    founder.role = evo::Role::grazer;
    world.admit_line(founder, "Yara");
    evo::Application application(std::move(world));
    application.stop_at_end = true;
    auto camera = window();
    application.set_documentary(true);
    film_until(application, camera, 60, [&] { return application.line_end() != nullptr; });
    REQUIRE(application.ended());
    REQUIRE(application.scene());
    const auto shown = *application.scene();
    const auto still = camera;
    application.advance(30, {}, camera);
    CHECK(application.scene()->story == shown.story);
    CHECK(application.scene()->seconds == shown.seconds);
    CHECK(camera.position == still.position);
    application.tell_line_end();
    REQUIRE_FALSE(application.ended());
    CHECK(application.documentary());
    application.advance(frame_seconds, {}, camera);
    CHECK((application.scene()->seconds > shown.seconds || !(application.scene()->story == shown.story)));
}

TEST_CASE("in the open world a new scene begins at least every twenty seconds, and only the uncovered land "
          "may differ from a run without the documentary (#647)") {
    evo::Application filmed(evo::stored_open_world()), plain(evo::stored_open_world());
    auto camera = window(), other = window();
    filmed.set_documentary(true);
    double since = 0, before = 0, longest = 0;
    std::size_t scenes = 0;
    for (int frame = 0; frame < 30 * 60; ++frame) {
        filmed.advance(frame_seconds, {}, camera);
        plain.advance(frame_seconds, {}, other);
        since += frame_seconds;
        if (const auto *scene = filmed.scene(); scene && (scenes == 0 || scene->seconds < before)) {
            ++scenes;
            since = 0;
        }
        before = filmed.scene() ? filmed.scene()->seconds : 0;
        longest = std::max(longest, since);
    }
    CHECK(scenes > 1);
    CHECK(longest < 20.1);
    CHECK(filmed.world().ticks() == plain.world().ticks());
    CHECK(without_squares(filmed.world()) == without_squares(plain.world()));
}

TEST_CASE(
    "in an open world of energy flows the documentary changes only what its camera uncovers: a run seen "
    "from the same places without it is the same run (#647)") {
    auto settings = evo::stored_open_world().settings();
    settings.ecology = evo::Ecology::flow;
    const auto flowing = [&] {
        return evo::World(settings, 1, evo::graduate_founders(evo::stored_schools()));
    };
    evo::Application filmed(flowing()), seen(flowing()), plain(flowing());
    auto camera = window(), at_rest = window();
    filmed.set_documentary(true);
    for (int frame = 0; frame < 20 * 60; ++frame) {
        filmed.advance(frame_seconds, {}, camera);
        auto same_places = camera;
        seen.advance(frame_seconds, {}, same_places);
        plain.advance(frame_seconds, {}, at_rest);
    }
    CHECK(filmed.world().ticks() == 20 * 60);
    CHECK(filmed.world().fingerprint() == seen.world().fingerprint());
    CHECK_FALSE(seen.documentary());
    CHECK_MESSAGE(plain.world().fingerprint() != filmed.world().fingerprint(),
                  "land that a camera uncovers grows plants, whoever moves the camera");
}

TEST_CASE("the documentary calls a birth, a catch or a death the first only when the whole run had none "
          "before, however late or often it is turned on (#647)") {
    auto application = hunt();
    auto camera = window();
    const auto times = [&](evo::StoryKind kind) -> std::optional<std::uint64_t> {
        const auto &tally = application.world().tally();
        switch (kind) {
        case evo::StoryKind::birth:
            return tally.births;
        case evo::StoryKind::caught:
            return tally.caught;
        case evo::StoryKind::starved:
            return tally.starved;
        case evo::StoryKind::old_age:
            return tally.aged;
        default:
            return std::nullopt;
        }
    };
    std::map<std::uint64_t, std::map<evo::StoryKind, std::uint64_t>> before;
    std::size_t firsts = 0, later = 0;
    std::optional<evo::Story> told;
    for (int frame = 0; frame < 3600; ++frame) {
        if (frame % 900 == 0)
            application.set_documentary(true);
        if (frame % 900 == 800)
            application.set_documentary(false);
        auto &now = before[application.world().ticks() + 1];
        for (const auto kind : {evo::StoryKind::birth, evo::StoryKind::caught, evo::StoryKind::starved,
                                evo::StoryKind::old_age})
            now[kind] = *times(kind);
        application.advance(frame_seconds, {}, camera);
        const auto *scene = application.scene();
        if (!scene || told == scene->story || !times(scene->story.kind))
            continue;
        told = scene->story;
        const bool had_one = before.at(told->tick).at(told->kind) > 0;
        CHECK_FALSE((told->first && had_one));
        firsts += told->first ? 1u : 0u;
        later += had_one ? 1u : 0u;
    }
    CHECK(firsts > 0);
    CHECK(later > 1);
}
