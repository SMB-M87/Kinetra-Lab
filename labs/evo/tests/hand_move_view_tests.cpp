#include "evo/hand_menu.h"
#include "evo/open_terrain.h"
#include "evo/open_world.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/session.h"
#include "evo/zoom_levels.h"

#include "hand_session.h"
#include "test_worlds.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::HandTool;
using evo::testing::hand_open;
using evo::testing::press_line;
using kinetra::Vec2;
using kinetra_lab::testing::rect_of;

struct Hand {
    Vec2 viewport;
    bool touch{};
};
constexpr std::array hands{Hand{{1280, 800}, false}, Hand{{390, 844}, true}, Hand{{844, 390}, true}};

Vec2 share_of(Vec2 viewport, Vec2 share) {
    return {viewport.x * share.x, viewport.y * share.y};
}

evo::World two_in_a_meadow() {
    auto settings = evo::testing::bare(2, 0);
    settings.half_extents = {40, 40};
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1e5f;
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    world = evo::testing::with_creature_at(world, 0, {0, 0});
    return evo::testing::with_creature_at(world, 1, {3, 6});
}

struct Mover {
    std::shared_ptr<kinetra_lab::GuideMemory> memory;
    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    bool touch;
    std::int64_t finger{100};
    std::vector<std::string> told;

    Mover(evo::World world, Hand hand, kinetra::SceneView view = {})
        : memory(kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "evo")),
          touch(hand.touch) {
        memory->view = view;
        session = evo::create_session(std::move(world), memory, evo::stored_open_world_hunter());
        camera.viewport = hand.viewport;
        application().time().set_paused(true);
        frames();
        if (touch)
            evo::testing::wake_touch(*session, input, camera, hand.viewport / 2);
        application().set_view(evo::View::lab);
        application().rules_open = false;
        application().map_folded = true;
        application().clear_selection();
        frames();
        application().executed = [this](std::string_view line) { told.emplace_back(line); };
    }
    evo::Application &application() { return session->application(); }
    const evo::Creature &creature() { return application().world().creatures()[0]; }
    void frames(int count = 2) { kinetra_lab::testing::run(*session, input, camera, count); }
    void look(Vec2 place, float zoom = 24) {
        camera.position = place;
        camera.pixels_per_unit = zoom;
        frames();
    }
    Vec2 on_screen(Vec2 place) const { return camera.world_to_screen(place); }
    void press(Vec2 at) {
        if (touch)
            input.touch_tap(finger++, at);
        else
            input.move_to(at).click();
        frames();
    }
    void open_menu() {
        evo::testing::open_hand(*session, input, camera, on_screen(creature().position));
        REQUIRE(hand_open(*session));
        REQUIRE(rect_of(*session, "evo.hand.move"));
    }
    void take_up() {
        open_menu();
        press_line(*session, input, camera, "evo.hand.move");
        if (touch)
            press_line(*session, input, camera, "evo.hand.move");
        REQUIRE(hand_open(*session));
        REQUIRE(told.empty());
    }
    bool moved() { return application().world().tally().moved > 0; }
    Vec2 free_spot(Vec2 wish) {
        const auto menu = rect_of(*session, "evo.hand.menu");
        for (float down = 0; down < camera.viewport.y; down += 10)
            for (const float way : {1.f, -1.f}) {
                const Vec2 at = wish + Vec2{0, way * down};
                if (at.y > 0 && at.y < camera.viewport.y && !(menu && menu->contains(at)) &&
                    std::ranges::none_of(
                        session->explained().entries(),
                        [&](const auto &entry) { return !entry.world && entry.rect.contains(at); }))
                    return at;
            }
        FAIL("no free spot on the screen");
        return wish;
    }
};
}

TEST_CASE(
    "MOVE is two clicks, by mouse and by finger: the line in the creature's menu, then the place, and the "
    "world changes in one act and the menu closes (#694)") {
    for (const auto hand : hands) {
        CAPTURE(hand.viewport.x);
        Mover play(two_in_a_meadow(), hand);
        play.look({0, 0}, 18);
        const auto id = play.creature().id;
        play.take_up();
        CHECK_FALSE(play.moved());
        const auto spot = play.free_spot(share_of(hand.viewport, {0.3f, 0.3f}));
        const auto place = play.camera.screen_to_world(spot);
        REQUIRE(play.application().touch_refusal(HandTool::move, place, id).empty());
        play.press(spot);
        CHECK(play.moved());
        CHECK(kinetra::distance(play.creature().position, place) < 0.01f);
        CHECK_FALSE(hand_open(*play.session));
        CHECK(play.told.size() == 1);
        const auto elsewhere = play.creature().position;
        play.press(play.free_spot(share_of(hand.viewport, {0.5f, 0.8f})));
        CHECK_MESSAGE(play.creature().position == elsewhere, "the next click moves nobody");
    }
}

TEST_CASE(
    "a click where the creature cannot stand moves nobody and keeps it taken up, and the next good place "
    "takes it (#694)") {
    for (const auto hand : hands) {
        CAPTURE(hand.viewport.x);
        Mover play(two_in_a_meadow(), hand);
        play.look({0, 0}, 18);
        play.take_up();
        const auto start = play.creature().position;
        const auto other = play.application().world().creatures()[1].position;
        play.look(other, 18);
        const auto on_the_other = play.free_spot(play.on_screen(other));
        REQUIRE(kinetra::distance(play.camera.screen_to_world(on_the_other), other) < 0.5f);
        play.press(on_the_other);
        CHECK_FALSE(play.moved());
        CHECK(hand_open(*play.session));
        CHECK(play.creature().position == start);
        CHECK_MESSAGE(play.application().chosen() == nullptr, "the click chooses nobody else");
        play.press(play.free_spot(share_of(hand.viewport, {0.3f, 0.3f})));
        CHECK(play.moved());
    }
}

TEST_CASE("a creature taken up is let go by a click on itself, a right click or a finger held still, and by "
          "its line in the menu (#694)") {
    for (const auto hand : hands) {
        CAPTURE(hand.viewport.x);
        Mover play(two_in_a_meadow(), hand);
        play.look({0, 0}, 18);
        const auto ground = share_of(hand.viewport, {0.3f, 0.3f});
        const auto check_free = [&] {
            CHECK_FALSE(play.moved());
            CHECK(play.creature().position == Vec2{0, 0});
        };
        play.take_up();
        play.press(play.on_screen(play.creature().position));
        CHECK_FALSE(hand_open(*play.session));
        play.application().clear_selection();
        play.frames();
        play.take_up();
        evo::testing::open_hand(*play.session, play.input, play.camera, play.free_spot(ground));
        CHECK_FALSE(hand_open(*play.session));
        check_free();
        play.take_up();
        press_line(*play.session, play.input, play.camera, "evo.hand.move");
        CHECK(hand_open(*play.session));
        play.press(play.free_spot(ground));
        CHECK_FALSE_MESSAGE(hand_open(*play.session), "a click on the ground closes the menu again");
        check_free();
        CHECK(play.told.empty());
    }
}

TEST_CASE("a creature taken up may leave the window, and closes the menu when it dies or LAB closes "
          "(#694)") {
    Mover play(two_in_a_meadow(), hands[0]);
    play.look({0, 0}, 60);
    play.take_up();
    play.look({-30, -30}, 60);
    CHECK(hand_open(*play.session));
    const auto spot = play.free_spot({400, 300});
    const auto place = play.camera.screen_to_world(spot);
    play.press(spot);
    CHECK(kinetra::distance(play.creature().position, place) < 0.01f);

    Mover to_play(two_in_a_meadow(), hands[0]);
    to_play.look({0, 0}, 60);
    to_play.take_up();
    to_play.look({-30, -30}, 60);
    to_play.application().set_view(evo::View::play);
    to_play.frames();
    CHECK_FALSE(hand_open(*to_play.session));

    auto dying = evo::testing::with_energy(two_in_a_meadow(), 0, 1e-6f);
    auto settings = dying.settings();
    settings.rest_cost = 1;
    Mover last(evo::testing::stores::restored(evo::testing::stored(dying), settings), hands[0]);
    last.look({0, 0}, 60);
    const auto id = last.creature().id;
    last.take_up();
    last.application().time().set_paused(false);
    last.frames(5);
    REQUIRE(std::ranges::none_of(last.application().world().creatures(),
                                 [&](const auto &creature) { return creature.id == id; }));
    CHECK_FALSE(hand_open(*last.session));
    last.press({400, 300});
    CHECK_FALSE(last.moved());
}

TEST_CASE("another line of the menu lets the creature go and does its own work (#694)") {
    for (const auto hand : hands) {
        CAPTURE(hand.viewport.x);
        Mover play(two_in_a_meadow(), hand);
        play.look({0, 0}, 18);
        play.take_up();
        press_line(*play.session, play.input, play.camera, "evo.hand.food");
        if (hand.touch)
            press_line(*play.session, play.input, play.camera, "evo.hand.food");
        CHECK(play.application().world().tally().scattered > 0);
        play.press(play.free_spot(share_of(hand.viewport, {0.3f, 0.3f})));
        CHECK_FALSE(play.moved());
    }
}

TEST_CASE("at REGION a dot is taken up and put across the land, by mouse and by finger, in 2D, 2.5D and 3D "
          "(#694, #630)") {
    for (const auto hand : hands)
        for (const auto mode :
             {kinetra::ViewMode::flat, kinetra::ViewMode::angled, kinetra::ViewMode::perspective}) {
            CAPTURE(hand.viewport.x);
            CAPTURE(static_cast<int>(mode));
            const kinetra::SceneView view{.mode = mode};
            const auto stored = evo::stored_open_world();
            const auto camp = stored.camps().front().center;
            Mover play(evo::testing::with_creature_at(stored, 0, camp + Vec2{0, 1}), hand, view);
            play.look(camp, evo::region_zoom);
            const auto id = play.creature().id;
            const auto eye = [&] { return kinetra::SceneCamera{play.camera, view}; };
            const auto dot = eye().screen(evo::dot_place(play.application(), play.creature()));
            REQUIRE(dot);
            evo::testing::open_hand(*play.session, play.input, play.camera, *dot);
            REQUIRE(rect_of(*play.session, "evo.hand.move"));
            for (int press = 0; press < (hand.touch ? 2 : 1); ++press)
                press_line(*play.session, play.input, play.camera, "evo.hand.move");
            std::optional<Vec2> spot;
            for (float across = 0.2f; across < 0.9f && !spot; across += 0.05f) {
                const auto at = play.free_spot(share_of(hand.viewport, {across, 0.6f}));
                if (play.application().touch_refusal(HandTool::move, eye().ground(at), id).empty())
                    spot = at;
            }
            REQUIRE(spot);
            const auto place = eye().ground(*spot);
            REQUIRE(kinetra::distance(place, camp) > 2);
            play.press(*spot);
            CHECK(play.moved());
            CHECK(kinetra::distance(play.creature().position, place) < 0.1f);
            CHECK(play.camera.pixels_per_unit == evo::region_zoom);
        }
}

TEST_CASE("a drag while a creature is taken up moves the view and not the creature, and the next click still "
          "puts it down (#694)") {
    for (const auto hand : hands) {
        CAPTURE(hand.viewport.x);
        Mover play(two_in_a_meadow(), hand);
        play.look({0, 0}, 18);
        play.take_up();
        const auto from = play.free_spot(share_of(hand.viewport, {0.3f, 0.3f}));
        const auto seen = play.camera.position;
        const auto start = play.creature().position;
        const auto finger = play.finger++;
        if (hand.touch)
            play.input.touch_down(finger, from);
        else
            play.input.move_to(from).press_button(kinetra::MouseButton::left);
        play.frames(1);
        for (int step = 1; step <= 6; ++step) {
            const auto at = from + Vec2{10.f * static_cast<float>(step), 0};
            if (hand.touch)
                play.input.touch_move(finger, at);
            else
                play.input.move_to(at);
            play.frames(1);
        }
        if (hand.touch)
            play.input.touch_up(finger);
        else
            play.input.release_button(kinetra::MouseButton::left);
        play.frames();
        CHECK(kinetra::distance(play.camera.position, seen) > 1);
        CHECK_FALSE(play.moved());
        CHECK(play.creature().position == start);
        CHECK(play.told.empty());
        REQUIRE(hand_open(*play.session));
        const auto spot = play.free_spot(share_of(hand.viewport, {0.3f, 0.3f}));
        const auto place = play.camera.screen_to_world(spot);
        REQUIRE(play.application().touch_refusal(HandTool::move, place, play.creature().id).empty());
        play.press(spot);
        CHECK(play.moved());
        CHECK(kinetra::distance(play.creature().position, place) < 0.01f);
    }
}

TEST_CASE(
    "with the cards of ? open a finger's tap on the ground reads and moves nobody, and with them closed it "
    "puts the creature down (#694)") {
    Mover play(two_in_a_meadow(), hands[1]);
    play.look({0, 0}, 18);
    play.take_up();
    const auto spot = play.free_spot(share_of(hands[1].viewport, {0.3f, 0.3f}));
    const auto help = rect_of(*play.session, "evo.hud.help");
    REQUIRE(help);
    play.press(help->center());
    REQUIRE(play.session->explaining());
    play.press(spot);
    CHECK_FALSE(play.moved());
    CHECK(play.told.empty());
    REQUIRE(hand_open(*play.session));
    play.press(help->center());
    REQUIRE_FALSE(play.session->explaining());
    play.press(spot);
    CHECK(play.moved());
}

TEST_CASE("a near miss on the creature taken up lets it go, within a finger's width by touch and a ring's by "
          "mouse, and a click farther off puts it down (#694)") {
    for (const auto hand : hands)
        for (const Vec2 side : {Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, -1}}) {
            CAPTURE(hand.viewport.x);
            CAPTURE(side.x);
            CAPTURE(side.y);
            Mover play(two_in_a_meadow(), hand);
            play.look({0, 0}, evo::region_zoom);
            const auto miss = [&](float pixels) {
                play.take_up();
                play.press(play.on_screen(play.creature().position) + side * pixels);
            };
            miss(hand.touch ? 20 : 6);
            CHECK_FALSE(play.moved());
            CHECK_FALSE(hand_open(*play.session));
            CHECK(play.told.empty());
            miss(hand.touch ? 26 : 10);
            CHECK(play.moved());
        }
}

TEST_CASE("a click on the name of the creature taken up lets it go too (#694, #615)") {
    for (const auto hand : hands) {
        CAPTURE(hand.viewport.x);
        auto world = evo::stored_open_world();
        world.admit_line({evo::testing::steady(0, 0), 0, evo::Role::grazer}, "YARA");
        Mover play(std::move(world), hand);
        const auto &creatures = play.application().world().creatures();
        const auto named = std::ranges::find_if(creatures, [](const evo::Creature &creature) {
            return creature.tribe >= evo::first_newcomer_tribe;
        });
        REQUIRE(named != creatures.end());
        const auto id = named->id;
        play.look(named->position, 12);
        const auto at = play.on_screen(named->position);
        evo::testing::open_hand(*play.session, play.input, play.camera, at);
        for (int press = 0; press < (hand.touch ? 2 : 1); ++press)
            press_line(*play.session, play.input, play.camera, "evo.hand.move");
        const auto name = rect_of(*play.session, "evo.newcomer.name");
        REQUIRE(name);
        const Vec2 end{name->right() - 1, name->center().y};
        REQUIRE(kinetra::distance(end, at) > 24);
        REQUIRE(evo::pressed_name(play.application(), kinetra::SceneCamera{play.camera, {}}, end, 0) == id);
        play.press(end);
        CHECK_FALSE(play.moved());
        CHECK_FALSE(hand_open(*play.session));
    }
}

TEST_CASE("with a grazer put at the far edge of the open world every zoom level, the map and the next group "
          "are still shown (#694)") {
    Mover play(evo::stored_open_world(), hands[0]);
    auto &application = play.application();
    const auto id = play.creature().id;
    const float edge = evo::OpenTerrain::coordinate_limit - 2 * evo::OpenTerrain::tile_size;
    Vec2 place{edge, -edge};
    while (!application.touch_refusal(HandTool::move, place, id).empty())
        place.x -= 1;
    REQUIRE(place.x > edge - 20);
    application.touch(HandTool::move, place, id);
    REQUIRE(play.moved());
    application.map_folded = false;
    application.time().set_paused(false);
    for (const auto level : evo::zoom_levels) {
        CAPTURE(evo::zoom_level_label(level));
        evo::Commands commands;
        commands.level = level;
        application.advance(0, commands, play.camera);
        CHECK_NOTHROW(play.frames(90));
        CHECK(kinetra::finite(play.camera.position));
    }
    evo::Commands next;
    next.next_cluster = true;
    application.advance(0, next, play.camera);
    CHECK_NOTHROW(play.frames(30));
}
