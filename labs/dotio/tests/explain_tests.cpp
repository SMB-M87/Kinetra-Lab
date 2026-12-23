#include "../src/cards.h"
#include "dotio/application.h"
#include "dotio/debug/menu.h"
#include "dotio/difficulty.h"
#include "dotio/ghost.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/replay_file.h"
#include "dotio/presentation/session.h"
#include "dotio/testing/worlds.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/menu_ids.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/debug_steer.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::check_place;
using kinetra_lab::testing::check_toolbar;
using kinetra_lab::testing::click_card;
using kinetra_lab::testing::count_shown;
using kinetra_lab::testing::overlap;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::run;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::unexplained;

constexpr Vec2 rest{900, 300};

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}

bool inspect_nearest(dotio::Application &application) {
    const auto player = application.simulation().get_player().body.position;
    const dotio::Enemy *nearest = nullptr;
    for (const auto &enemy : application.simulation().get_enemies())
        if (enemy.is_active && (!nearest || kinetra::length(enemy.body.position - player) <
                                                kinetra::length(nearest->body.position - player)))
            nearest = &enemy;
    if (nearest)
        application.select_enemy(dotio::to_world(nearest->body.position));
    return application.selected_enemy() != nullptr;
}

}

TEST_CASE("each difficulty shows nothing without an explain card" * doctest::test_suite("long")) {
    for (std::size_t difficulty = 0; difficulty < dotio::difficulty_names().size(); ++difficulty) {
        INFO(dotio::difficulty_names()[difficulty]);
        auto session = dotio::create_session(42, difficulty, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        application.simulation().set_after_death(dotio::AfterDeath::restart);
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 600);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "dotio.object.player"));
        CHECK(shows(*session, "dotio.object.wall"));
        CHECK(shows(*session, "dotio.hud.health"));

        application.debug = true;
        run(*session, input, camera, 1);
        click_card(*session, input, camera, "dotio.settings.debug_button", rest);
        application.statistics = application.frame_times = true;
        for (std::size_t layer = 0; layer < dotio::layer_count; ++layer)
            application.layers.select(static_cast<dotio::Layer>(layer));
        for (const std::string_view section :
             {"dotio.menu.simulation", "dotio.menu.layers", "dotio.menu.enemies", "dotio.menu.spawning",
              "dotio.menu.systems"}) {
            INFO(section);
            if (count_shown(*session, section) > 0 && section != "dotio.menu.simulation")
                click_card(*session, input, camera, section, rest);
            run(*session, input, camera);
            CHECK(unexplained(*session) == 0);
            if (section == "dotio.menu.layers")
                CHECK(shows(*session, "dotio.layer.hiding_hits"));
            if (section == "dotio.menu.systems")
                CHECK(shows(*session, "dotio.menu.clamp_player"));
        }
        CHECK(shows(*session, "dotio.hud.population"));
        CHECK(shows(*session, "dotio.hud.rates"));
        CHECK(shows(*session, "dotio.hud.frame_times"));

        REQUIRE(inspect_nearest(application));
        run(*session, input, camera);
        CHECK(shows(*session, "dotio.inspector.panel"));
        CHECK(shows(*session, "dotio.inspector.close"));
        CHECK(unexplained(*session) == 0);
        application.ghost = true;
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);

        click_card(*session, input, camera, "dotio.settings.settings_button", rest);
        CHECK(shows(*session, "dotio.settings.panel"));
        CHECK(shows(*session, "dotio.settings.difficulty"));
        CHECK_FALSE(shows(*session, "dotio.hud.help"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("every crate has its card: a cracked one its own, a whole one that of a crate (#478)") {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    auto &world = session->application().simulation();
    dotio::math::GridEntry cell{18, 18 + 32 * 5};
    while (world.grid().terrain_cell(42, cell.row, cell.column) != 0 || !dotio::crate_gift(42, cell))
        cell.column += 32;
    world.get_player().body.position = dotio::Grid::center_of(cell) - world.world_offset() - Vec2{0, 60};
    run(*session, input, camera, 1);
    const auto &crates = world.get_objects();
    const auto cracked =
        std::ranges::count_if(crates, [](const auto &crate) { return crate.gift.has_value(); });
    REQUIRE(cracked > 0);
    REQUIRE(cracked < std::ssize(crates));
    const auto shown = [&](std::string_view card) {
        return std::ranges::count_if(session->explained().entries(),
                                     [card](const auto &entry) { return entry.world && entry.card == card; });
    };
    CHECK(shown("dotio.object.cracked_crate") == cracked);
    CHECK(shown("dotio.object.crate") == std::ssize(crates) - cracked);
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("an elite has its card around the card of its state, and a large gift its own (#479)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &world = session->application().simulation();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    session->application().time().set_paused(true);
    const auto cards = [&] {
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        std::vector<std::string_view> shown;
        for (const auto &entry : session->explained().entries())
            if (entry.world &&
                (entry.card == "dotio.object.elite" || entry.card == "dotio.object.large_gift" ||
                 entry.card.starts_with("dotio.state")))
                shown.push_back(entry.card);
        return shown;
    };
    const auto player = world.get_player().body.position;
    for (auto &other : world.get_enemies())
        other.is_active = false;
    auto &enemy = world.get_enemies()[0];
    enemy.reset();
    enemy.body.position = player + Vec2{100, 0};
    const std::string_view state = "dotio.state.wander", elite = "dotio.object.elite";
    CHECK(cards() == std::vector{state});
    enemy.set_elite(true);
    enemy.reset();
    CHECK(cards() == std::vector{elite, state});
    world.add_gift({.kind = dotio::GiftKind::mana, .position = player - Vec2{100, 0}, .large = true});
    CHECK(cards() == std::vector{std::string_view("dotio.object.large_gift"), elite, state});
}

TEST_CASE("the hunter's warning, its arrow and the hunter each have their card (#479)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &world = session->application().simulation();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    session->application().time().set_paused(true);
    const auto shown = [&](std::string_view card) {
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        return std::ranges::count_if(session->explained().entries(),
                                     [card](const auto &entry) { return entry.card == card; });
    };
    CHECK(shown("dotio.hud.hunter") == 0);
    CHECK(shown("dotio.object.hunter") == 0);
    dotio::testing::call_hunter(world);
    CHECK(shown("dotio.hud.hunter") == 3);
    CHECK(shown("dotio.object.hunter") == 0);
    dotio::testing::send_hunter(world, world.get_player().body.position + Vec2{100, 0});
    CHECK(shown("dotio.hud.hunter") == 0);
    CHECK(shown("dotio.object.hunter") == 1);
    world.hunter()->is_active = false;
    CHECK(shown("dotio.object.hunter") == 0);
}

TEST_CASE("a hunter's card answers on its whole ring, not on its body alone, and not beyond (#479)") {
    constexpr float body_edge = dotio::Enemy::hunter_radius, ring = 33;
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto &world = application.simulation();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    application.time().set_paused(true);
    const auto &hunter = dotio::testing::send_hunter(world, world.get_player().body.position + Vec2{100, 0});
    run(*session, input, camera, 1);
    auto drawn = camera;
    drawn.position = drawn.position + dotio::drawn_camera_shift(application);
    const auto answers = [&](Vec2 way, float reach) {
        const Vec2 at = dotio::to_world(hunter.body.position + way * reach);
        const auto *entry = kinetra::ui::explained_at(session->explained(), drawn.world_to_screen(at), drawn);
        return entry && entry->card == "dotio.object.hunter";
    };
    for (const Vec2 way : {Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}, Vec2{0, -1}}) {
        CAPTURE(way.x);
        CAPTURE(way.y);
        CHECK(answers(way, body_edge - 1));
        CHECK(answers(way, ring - 1));
        CHECK_FALSE(answers(way, ring + 2));
    }
}

TEST_CASE("a cage, the ally and its bolt each have their card (#480)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &world = session->application().simulation();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    session->application().time().set_paused(true);
    const auto shown = [&](std::string_view card) {
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        return std::ranges::count_if(session->explained().entries(),
                                     [card](const auto &entry) { return entry.world && entry.card == card; });
    };
    REQUIRE_FALSE(world.cages().all().empty());
    CHECK(shown("dotio.object.cage") == std::ssize(world.cages().all()));
    CHECK(shown("dotio.object.ally") == 0);
    CHECK(shown("dotio.object.ally_bolt") == 0);
    world.ally().free(world.get_player().body.position + Vec2{60, 0});
    world.add_ally_bolt(world.get_player().body.position + Vec2{0, 60}, {});
    CHECK(shown("dotio.object.ally") == 1);
    CHECK(shown("dotio.object.ally_bolt") == 1);
    world.ally().leave();
    CHECK(shown("dotio.object.ally") == 0);
}

TEST_CASE("a first start shows neither a tour nor a hint strip, and the world runs (#938)") {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 120);
    CHECK(shows(*session, "dotio.hud.help"));
    CHECK_FALSE(shows(*session, "dotio.hud.hints"));
    CHECK_FALSE(shows(*session, "dotio.menu.panel"));
    CHECK_FALSE(application.paused());
    CHECK(unexplained(*session) == 0);
    click_card(*session, input, camera, "dotio.hud.help", rest);
    run(*session, input, camera, 60);
    CHECK_FALSE(application.paused());
    CHECK_FALSE(shows(*session, "dotio.menu.panel"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("the touch sticks have cards, clear the HUD and outlast the settings panel") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{800, 400}, Vec2{360, 640}}) {
        INFO(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        auto &application = session->application();
        application.debug = application.statistics = true;
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "dotio.hud.move_stick"));
        input.touch_tap(1, {viewport.x / 2, viewport.y / 3});
        run(*session, input, camera);
        CHECK(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        const auto move = rect_of(*session, "dotio.hud.move_stick");
        const auto fire = rect_of(*session, "dotio.hud.fire_stick");
        REQUIRE(move.has_value());
        REQUIRE(fire.has_value());
        for (const std::string_view line : {"dotio.hud.health", "dotio.hud.mana", "dotio.hud.bullet_speed",
                                            "dotio.hud.rates", "dotio.hud.population"}) {
            INFO(line);
            if (const auto shown = rect_of(*session, line)) {
                CHECK_FALSE(overlap(*move, *shown));
                CHECK_FALSE(overlap(*fire, *shown));
            }
        }

        const auto tap = [&](std::string_view card) {
            const auto button = rect_of(*session, card);
            INFO(card);
            REQUIRE(button.has_value());
            input.touch_tap(2, button->center());
            run(*session, input, camera);
        };
        tap("dotio.settings.settings_button");
        REQUIRE(shows(*session, "dotio.settings.panel"));
        tap("dotio.settings.resume");
        REQUIRE_FALSE(shows(*session, "dotio.settings.panel"));
        CHECK(session->device() == kinetra::Device::touch);
        REQUIRE(shows(*session, "dotio.hud.fire_stick"));
        auto &player = application.simulation().get_player();
        player.cooldown = 0;
        player.mana = player.max_mana;
        input.touch_down(3, fire->center());
        run(*session, input, camera, 1);
        input.touch_move(3, fire->center() - Vec2{0, fire->size.y / 2});
        run(*session, input, camera, 1);
        CHECK_MESSAGE(player.cooldown > 0, "the FIRE stick must fire after the settings panel");
        input.touch_up(3);
        run(*session, input, camera, 1);
    }
}

TEST_CASE("Dotio's touch cards lie on the sticks, also under a finger beside them, and the bars stand in the "
          "middle between them (#1275)") {
    struct Screen {
        Vec2 viewport;
        float scale;
    };
    for (const auto &[viewport, scale] :
         {Screen{{1280, 800}, 1.5f}, Screen{{800, 400}, 1}, Screen{{360, 640}, 0.9f}}) {
        CAPTURE(viewport.x);
        auto session = dotio::create_session(42, dotio::default_difficulty);
        session->application().debug = session->application().statistics = true;
        auto camera = window();
        camera.viewport = viewport;
        kinetra_lab::testing::TouchSession touch{*session, camera};
        touch.show_controls();
        const float stick = 96 * scale, edge = 24 * scale;
        const float top = viewport.y - edge - stick;
        const auto check_sticks = [&] {
            check_place(*session, "dotio.hud.move_stick", {{edge, top}, {stick, stick}});
            check_place(*session, "dotio.hud.fire_stick", {{viewport.x - edge - stick, top}, {stick, stick}});
        };
        check_sticks();
        const auto health = rect_of(*session, "dotio.hud.health");
        REQUIRE(health.has_value());
        const float grip = dotio::hud_grip_size(viewport);
        CHECK(health->center().x == doctest::Approx((viewport.x + grip) / 2));
        CHECK(health->left() - grip >= edge + stick);
        CHECK(health->right() <= viewport.x - edge - stick);
        for (const std::string_view line : {"dotio.hud.rates", "dotio.hud.population"}) {
            CAPTURE(line);
            const auto shown = rect_of(*session, line);
            REQUIRE(shown.has_value());
            CHECK(shown->bottom() <= top - 10);
        }
        touch.input.touch_down(5, Vec2{edge + stick, top});
        touch.frames(1);
        check_sticks();
        touch.input.touch_up(5);
        touch.frames(1);
    }
}

TEST_CASE("Dotio's frame graph has its card under the inspector with room for the statistics, and back in "
          "the corner while the settings hide the inspector (#1275)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    camera.viewport = {1280, 300};
    SyntheticInput input;
    input.move_to({640, 150});
    run(*session, input, camera);
    CHECK_FALSE(shows(*session, "dotio.hud.frame_times"));
    application.debug = application.frame_times = true;
    run(*session, input, camera);
    check_place(*session, "dotio.hud.frame_times", {{1024, 4}, {248, 92}});

    application.simulation().set_after_death(dotio::AfterDeath::restart);
    for (int second = 0; second < 10 && !inspect_nearest(application); ++second)
        run(*session, input, camera, 60);
    REQUIRE(application.selected_enemy());
    run(*session, input, camera, 1);
    const auto inspector = rect_of(*session, "dotio.inspector.panel");
    REQUIRE(inspector.has_value());
    CHECK(shows(*session, "dotio.inspector.close"));
    CHECK(shows(*session, "dotio.inspector.lock"));
    check_place(*session, "dotio.hud.frame_times", {{1024, inspector->bottom() + 8}, {248, 92}});
    CHECK(rect_of(*session, "dotio.hud.frame_times")->bottom() <= 300 - kinetra_lab::statistics_space);

    click_card(*session, input, camera, "dotio.settings.settings_button", {640, 150});
    REQUIRE(shows(*session, "dotio.settings.panel"));
    CHECK_FALSE(shows(*session, "dotio.inspector.panel"));
    check_place(*session, "dotio.hud.frame_times", {{1024, 4}, {248, 92}});
}

TEST_CASE("the keys move Dotio's player and a gamepad button reaches Dotio, unlike Evo and i4sim (#1075)") {
    auto session = dotio::create_session(42, dotio::default_difficulty);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    input.touch_tap(1, rest);
    run(*session, input, camera);
    REQUIRE(session->device() == kinetra::Device::touch);
    input.tap(kinetra::Key::pad_a);
    run(*session, input, camera);
    CHECK_MESSAGE(session->device() == kinetra::Device::keyboard,
                  "a gamepad button hides the touch controls");
    for (const kinetra::Key key : {kinetra::Key::d, kinetra::Key::right}) {
        INFO(static_cast<int>(key));
        const auto start = application.simulation().get_player().body.position;
        input.press(key);
        run(*session, input, camera, 30);
        input.release(key);
        run(*session, input, camera, 1);
        CHECK(application.simulation().get_player().body.position.x > start.x);
    }
}

TEST_CASE("a seeded run shows the card of every AI state" * doctest::test_suite("long")) {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    application.debug = true;
    application.invulnerable = true;
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    const std::set<std::string_view> states{"dotio.state.wander", "dotio.state.attack", "dotio.state.pursue",
                                            "dotio.state.recover", "dotio.state.kamikaze"};
    std::set<std::string_view> seen;
    for (int frame = 0; frame < 60 * 240 && seen.size() < states.size(); ++frame) {
        run(*session, input, camera, 1);
        for (const auto &entry : session->explained().entries())
            if (entry.world && states.contains(entry.card))
                seen.insert(*states.find(entry.card));
    }
    for (const auto card : states) {
        INFO(card);
        CHECK(seen.contains(card));
    }
}

TEST_CASE("every gift has the card of its kind until it is taken, below the player on it (#478)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &world = session->application().simulation();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    const auto check = [&] {
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        std::vector<std::string_view> expected, shown;
        for (const auto &gift : world.gifts())
            expected.emplace_back(gift.kind == dotio::GiftKind::mana ? "dotio.object.gift_mana"
                                                                     : "dotio.object.gift_health");
        expected.emplace_back("dotio.object.player");
        for (const auto &entry : session->explained().entries())
            if (entry.world &&
                (entry.card.starts_with("dotio.object.gift") || entry.card == "dotio.object.player"))
                shown.push_back(entry.card);
        CHECK(shown == expected);
    };
    const auto laid = world.gifts().size();
    REQUIRE(laid > 0);
    check();
    auto &player = world.get_player();
    player.health = player.max_health;
    player.mana = player.max_mana;
    for (const auto kind : {dotio::GiftKind::mana, dotio::GiftKind::health})
        world.add_gift({.kind = kind, .position = player.body.position});
    check();
    REQUIRE(world.gifts().size() == laid + 2);
    player.mana -= 30;
    check();
    CHECK(world.gifts().size() == laid + 1);
}

TEST_CASE("every row of the debug menu has an explain card") {
    const auto cards = dotio::dotio_cards();
    const auto check = [&cards](const std::vector<kinetra::DebugEntry> &rows) {
        for (const auto &row : rows) {
            INFO(row.label);
            CHECK(cards.contains(row.card));
        }
    };
    dotio::Application application(42, dotio::Difficulty::medium);
    for (std::size_t layer = 0; layer < dotio::layer_count; ++layer)
        application.layers.select(static_cast<dotio::Layer>(layer));
    for (const std::string_view section : {"SIMULATION", "LAYERS", "ENEMIES", "SPAWNING", "SYSTEMS"}) {
        for (const auto &row : application.debug_entries())
            if (row.label == section && row.depth == 0 && !row.active())
                row.action();
        const auto rows = application.debug_entries();
        check(rows);
        for (const auto &row : rows)
            if (row.kind == kinetra::DebugEntryKind::group && row.depth > 0) {
                row.action();
                check(application.debug_entries());
                row.action();
            }
    }
}

TEST_CASE("in every state of the debug menu a row has a card, and a label that Dotio's sections share gets "
          "its own section's card (#1277)") {
    dotio::Application application(42);
    const auto menu = kinetra_lab::testing::menu_ids([&] { return application.debug_entries(); });
    for (const auto &problem : menu.problems)
        FAIL_CHECK(problem);
    CHECK(menu.cards.size() > 30);
    for (const auto &missing : kinetra_lab::testing::rows_without_card(menu, dotio::dotio_cards()))
        FAIL_CHECK(missing);
    using RowCard = std::pair<std::string_view, std::string_view>;
    for (const auto &[row, card] : {RowCard{"dotio.layers.paths.wander", "dotio.layer.wander"},
                                    {"dotio.enemies.wander", "dotio.menu.wander"},
                                    {"dotio.layers.forces.passing", "dotio.layer.passing"},
                                    {"dotio.enemies.passing", "dotio.menu.passing"}}) {
        CAPTURE(row);
        const auto found = menu.cards.find(std::string(row));
        REQUIRE(found != menu.cards.end());
        CHECK(found->second == card);
    }
}

TEST_CASE("Dotio's toolbar holds SETTINGS and ?, and DEBUG beside ? in debug mode only (#939)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    const std::vector<std::string> two{"dotio.settings.settings_button", "dotio.hud.help"},
        three{"dotio.settings.settings_button", "dotio.hud.help", "dotio.settings.debug_button"};
    {
        INFO("Dotio starts without debug mode: two buttons");
        REQUIRE_FALSE(application.debug);
        check_toolbar(*session, two);
    }
    application.debug = true;
    run(*session, input, camera, 1);
    {
        INFO("debug mode on: three buttons");
        check_toolbar(*session, three);
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("Space, T and V change nothing in Dotio's time with debug mode off, and hold it with debug mode "
          "on (#939)") {
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    auto &time = application.time();
    REQUIRE_FALSE(application.debug);
    REQUIRE_FALSE(time.paused());

    INFO("debug mode off: no key reaches the time");
    for (const kinetra::Key key : {kinetra::Key::space, kinetra::Key::t, kinetra::Key::v}) {
        CAPTURE(static_cast<int>(key));
        input.tap(key);
        run(*session, input, camera, 1);
        CHECK_FALSE(time.paused());
        CHECK_FALSE(time.step_pending());
        CHECK(time.speed() == 1.0);
    }

    INFO("debug mode on: the same keys pause, step and slow down");
    application.debug = true;
    input.tap(kinetra::Key::space);
    run(*session, input, camera, 1);
    CHECK(time.paused());
    input.tap(kinetra::Key::v);
    run(*session, input, camera, 1);
    CHECK(time.speed() == 0.5);
    input.tap(kinetra::Key::space);
    run(*session, input, camera, 1);
    CHECK_FALSE(time.paused());
    input.tap(kinetra::Key::t);
    run(*session, input, camera, 1);
    CHECK_MESSAGE(time.paused(), "one tick leaves the run paused");
}

TEST_CASE("explain mode shows the HUD's grips, its opacity buttons and RESET HUD with their cards (#943)") {
    auto camera = window();
    auto session = dotio::create_session(42, dotio::default_difficulty);
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    for (const auto card : {"dotio.hud.map_grip", "dotio.hud.bars_grip", "dotio.hud.map_opacity",
                            "dotio.hud.bars_opacity", "dotio.hud.map_minimize"}) {
        INFO(card);
        CHECK(count_shown(*session, card) == 1);
        CHECK(session->cards().find(card) != nullptr);
    }
    CHECK(unexplained(*session) == 0);
    const auto grip = rect_of(*session, "dotio.hud.bars_grip"),
               fade = rect_of(*session, "dotio.hud.bars_opacity");
    REQUIRE(grip.has_value());
    REQUIRE(fade.has_value());
    CHECK_FALSE(overlap(*grip, *fade));
    CHECK_FALSE(
        overlap(*rect_of(*session, "dotio.hud.map_opacity"), *rect_of(*session, "dotio.hud.map_minimize")));

    input.tap(kinetra::Key::control);
    run(*session, input, camera);
    CHECK(count_shown(*session, "dotio.settings.reset_hud") >= 1);
    CHECK(count_shown(*session, "dotio.hud.map_grip") == 0);
    CHECK(unexplained(*session) == 0);
}

TEST_CASE(
    "a switch through the debug menu in a window is a swap record at the tick and frame it takes effect "
    "before (#424)") {
    kinetra::Log log(kinetra::LogLevel::trace);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(100);
    auto session = dotio::create_session(42, 0, std::make_shared<kinetra_lab::GuideMemory>());
    session->attach_log(&log);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    std::uint64_t ticks = 0, frames = 0;
    const auto frame = [&] {
        session->advance(1.0 / 60, input.next_frame(), camera);
        ticks += application.ticks_run();
        ++frames;
    };
    for (int at = 0; at < 30; ++at)
        frame();
    REQUIRE(ticks > 0);
    application.debug = true;
    frame();
    const auto card = rect_of(*session, "dotio.settings.debug_button");
    REQUIRE(card.has_value());
    input.move_to(card->center()).click();
    frame();
    input.move_to(rest);
    frame();
    const auto click = [&](std::string_view label) {
        input.move_to(kinetra_lab::debug_row_point(camera.viewport, session->debug_rows(), label)).click();
        frame();
    };
    click(kinetra::systems_section);
    for (const auto &record : ring.records())
        CHECK_MESSAGE(record.category != kinetra::swap_category, "opening a section is no swap");
    const auto tick_before = ticks, frame_before = frames;
    click("MOVE ENEMIES");
    std::vector<kinetra::LogRecord> swaps;
    for (const auto &record : ring.records())
        if (record.category == kinetra::swap_category)
            swaps.push_back(record);
    REQUIRE(swaps.size() == 1);
    const auto &swap = swaps.front();
    CHECK(swap.message == "swap");
    CHECK(swap.time == kinetra::LogTime{tick_before, frame_before});
    REQUIRE(swap.fields.size() == 5);
    CHECK(swap.fields[0] == kinetra::LogField("id", std::string("dotio.systems.move_enemies")));
    CHECK(swap.fields[1] == kinetra::LogField("label", std::string("MOVE ENEMIES")));
    CHECK(swap.fields[2] == kinetra::LogField("op", std::string("action")));
    CHECK(swap.fields[3] == kinetra::LogField("old", true));
    CHECK(swap.fields[4] == kinetra::LogField("new", false));
}

namespace {
kinetra::Camera2D dotio_camera(Vec2 viewport) {
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    camera.pixels_per_unit = dotio::initial_zoom;
    return camera;
}
}

TEST_CASE("on a phone Dotio's explain card keeps clear of its touch sticks wherever the finger rests" *
          doctest::test_suite("long")) {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, dotio_camera({844, 390})};
    touch.show_controls();
    const auto areas = kinetra_lab::testing::shown_areas(dotio::touch_controls(), touch.camera.viewport);
    REQUIRE(areas.size() == 2);
    touch.tap_help();
    REQUIRE(session->explaining());
    const auto sweep = kinetra_lab::testing::sweep_explain_cards(touch, areas);
    CHECK(sweep.shown > 0);
    for (const Vec2 point : sweep.covering)
        FAIL_CHECK("the card covers a stick with the finger at " << point.x << "," << point.y);
}

TEST_CASE("Dotio hides its touch sticks for digits typed into its debug menu") {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, std::make_shared<kinetra_lab::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, dotio_camera({1280, 800})};
    touch.show_controls();
    REQUIRE(touch.shows("dotio.hud.move_stick"));
    const auto seen = kinetra_lab::testing::type_digit_on_debug_row(touch, "dotio.hud.move_stick");
    REQUIRE_MESSAGE(seen.shown_with_finger, "the sticks show while a finger rests on the menu");
    CHECK_FALSE_MESSAGE(seen.shown_after_digit, "a digit the debug menu kept still hides them");
}

TEST_CASE("the best run's ghost, its trail, its shots and the kills ahead answer with their cards (#1120)") {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v2-seed-42.txt");
    std::ostringstream text;
    text << in.rdbuf();
    for (const Vec2 viewport : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        REQUIRE(store->write(dotio::best_replay_entry(dotio::Difficulty::hard), text.str()));
        const auto kept = dotio::open_replay(text.str());
        REQUIRE(kept.replay);
        dotio::RecordBook records;
        records.set(
            dotio::Difficulty::hard,
            dotio::Record{.seconds_survived = float(kept.replay->last_tick - kept.replay->first_tick) / 60.f,
                          .kills = kept.replay->kills,
                          .date = "2026-12-20"});
        REQUIRE(dotio::save_records(*store, records));
        auto session = dotio::create_session(42, static_cast<std::size_t>(dotio::Difficulty::hard),
                                             kinetra_lab::guide_memory(store, "dotio"));
        auto &application = session->application();
        auto &world = application.simulation();
        auto camera = dotio_camera(viewport);
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y * 0.8f});
        const auto card_at = [&](Vec2 absolute) {
            auto drawn = camera;
            drawn.position = drawn.position + dotio::drawn_camera_shift(application);
            const auto *entry = kinetra::ui::explained_at(
                session->explained(), drawn.world_to_screen(dotio::to_world(absolute - world.world_offset())),
                drawn);
            return entry ? entry->card : std::string();
        };
        bool body = false, trail = false, shot = false;
        for (int frame = 0; frame < 120; ++frame) {
            run(*session, input, camera, 1);
            const auto &ghost = session->best_run_ghost();
            REQUIRE(ghost.shown());
            CHECK(unexplained(*session) == 0);
            body = body || card_at(ghost.position()) == "dotio.object.best_run";
            trail = trail || card_at(ghost.trail().points().front()) == "dotio.object.best_run_trail";
            for (const auto &bolt : ghost.bolts())
                shot = shot || card_at(bolt) == "dotio.object.best_run_shot";
        }
        CHECK(body);
        CHECK(trail);
        CHECK(shot);
        const auto time = rect_of(*session, "dotio.object.best_run");
        REQUIRE(time);
        CHECK(time->size.x > 30);
        CHECK_FALSE(shows(*session, "dotio.hud.best_run"));

        auto &enemy = world.get_enemies()[0];
        enemy.reset();
        enemy.body.position = world.get_player().body.position - Vec2{100, 0};
        enemy.is_active = true;
        enemy.frozen = false;
        for (int hit = 0; hit < 10 && world.round_kills() == 0; ++hit) {
            world.add_bolt(enemy.body.position, {1, 0});
            world.update_bolts(1);
        }
        REQUIRE(world.round_kills() == 1);
        run(*session, input, camera, 1);
        CHECK(session->best_run_ghost().kills_ahead() == 1);
        const auto line = rect_of(*session, "dotio.hud.best_run");
        REQUIRE(line);
        CHECK(line->left() >= 0);
        CHECK(line->right() <= viewport.x);
        CHECK(line->bottom() < viewport.y / 3);
        const auto *entry = kinetra::ui::explained_at(session->explained(), line->center(), camera);
        REQUIRE(entry);
        CHECK(entry->card == "dotio.hud.best_run");
        CHECK(unexplained(*session) == 0);
    }
}
